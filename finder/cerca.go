// Ricerca dei dispositivi.
//
//  1. mDNS: chi risponde al servizio _esp-now-home._tcp (subito; firmware dal 2026-12-19). Basta l'indirizzo di chi
//     risponde, il resto lo dice /enh.json. Si chiede da una porta qualsiasi: la risposta torna solo a noi.
//  2. Scansione della porta 80 di tutta la rete: trova anche i firmware di prima e funziona dove mDNS è bloccato.
//
// Riconoscimento: GET /enh.json (lib/protocol/annuncio.h); se non c'è, dalla pagina principale.
package main

import (
	"bytes"
	"context"
	"encoding/binary"
	"encoding/json"
	"io"
	"net"
	"net/http"
	"net/netip"
	"regexp"
	"runtime"
	"sort"
	"strings"
	"sync"
	"time"
)

const (
	inParallelo = 64                     // collegamenti insieme: di più mettono in difficoltà i router piccoli
	attesaPorta = 900 * time.Millisecond // per host; la WiFi di un ESP può metterci mezzo secondo
	maxHost     = 1024                   // reti più grandi di una /22: solo la /24 di questo computer
)

var nomeLocale = regexp.MustCompile(`^[a-z0-9-]{1,63}\.local$`)

// Servizio mDNS dei nostri dispositivi (variabile per le prove)
var servizio = "_esp-now-home._tcp.local"

// Dispositivo trovato, come va alla pagina.
type Dispositivo struct {
	IP   string `json:"ip"`
	Tipo string `json:"tipo"` // rete, camera, citofono, stampante, hmi
	Nome string `json:"nome"`
	// nome .local fisso, con le ultime 4 cifre del MAC (telecamere, citofono, stampante)
	Indirizzo string `json:"indirizzo"`
	Mac       string `json:"mac"`
	Versione  string `json:"versione"`
	Chiusa    bool   `json:"chiusa"` // abbinata all'ESP rete: la pagina vuole la chiave, si apre da lì
	Wifi      bool   `json:"wifi"`   // false = raggiunto dalla sua rete di configurazione: manca la WiFi di casa
}

type StatoRicerca struct {
	InCorso     bool          `json:"inCorso"`
	Fatti       int           `json:"fatti"`
	Totale      int           `json:"totale"`
	Reti        []string      `json:"reti"`
	Dispositivi []Dispositivo `json:"dispositivi"`
}

type Ricerca struct {
	mu    sync.Mutex
	stato StatoRicerca
	visti map[string]bool // indirizzi già controllati in questo giro
}

// Niente proxy (gli indirizzi sono di casa) e niente collegamenti tenuti aperti (gli ESP ne hanno pochi).
// I redirect non si seguono: un dispositivo della rete non deve poterci mandare altrove.
var cliente = &http.Client{
	Timeout: 6 * time.Second,
	Transport: &http.Transport{
		Proxy:             nil,
		DisableKeepAlives: true,
		DialContext:       (&net.Dialer{Timeout: 3 * time.Second}).DialContext,
	},
	CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse },
}

func (r *Ricerca) Stato() StatoRicerca {
	r.mu.Lock()
	defer r.mu.Unlock()
	s := r.stato
	s.Dispositivi = append([]Dispositivo{}, r.stato.Dispositivi...)
	s.Reti = append([]string{}, r.stato.Reti...)
	return s
}

func (r *Ricerca) ConFoto(ip string) bool {
	for _, d := range r.Stato().Dispositivi {
		if d.IP == ip {
			return (d.Tipo == "camera" || d.Tipo == "citofono") && !d.Chiusa && d.Wifi
		}
	}
	return false
}

// Esegui fa un giro completo; se ce n'è già uno in corso non fa niente.
func (r *Ricerca) Esegui(ctx context.Context) {
	reti, indirizzi := retiLocali()
	host := elencoHost(reti)
	r.mu.Lock()
	if r.stato.InCorso {
		r.mu.Unlock()
		return
	}
	r.stato = StatoRicerca{InCorso: true, Totale: len(host)}
	for _, p := range reti {
		r.stato.Reti = append(r.stato.Reti, p.String())
	}
	r.visti = map[string]bool{}
	r.mu.Unlock()

	var wg sync.WaitGroup
	for _, ip := range indirizzi {
		wg.Add(1)
		go func() {
			defer wg.Done()
			r.mdns(ctx, ip, reti)
		}()
	}
	coda := make(chan netip.Addr)
	for range inParallelo {
		wg.Add(1)
		go func() {
			defer wg.Done()
			for ip := range coda {
				r.prova(ctx, ip)
				r.mu.Lock()
				r.stato.Fatti++
				r.mu.Unlock()
			}
		}()
	}
	for _, ip := range host {
		coda <- ip
	}
	close(coda)
	wg.Wait()
	r.mu.Lock()
	r.stato.InCorso = false
	r.mu.Unlock()
}

// prova: porta 80 aperta? Due tentativi (il primo pacchetto verso un ESP che dorme o un ARP lento si perde spesso).
func (r *Ricerca) prova(ctx context.Context, ip netip.Addr) {
	d := net.Dialer{Timeout: attesaPorta}
	for range 2 {
		c, err := d.DialContext(ctx, "tcp4", net.JoinHostPort(ip.String(), "80"))
		if err == nil {
			c.Close()
			r.controlla(ip.String())
			return
		}
		if e, ok := err.(net.Error); !ok || !e.Timeout() {
			return // porta chiusa o host irraggiungibile: inutile insistere
		}
	}
}

// controlla riconosce il dispositivo e lo aggiunge all'elenco, una volta sola per indirizzo.
func (r *Ricerca) controlla(ip string) {
	r.mu.Lock()
	if r.visti[ip] {
		r.mu.Unlock()
		return
	}
	r.visti[ip] = true
	r.mu.Unlock()

	d, ok := riconosci(ip)
	if !ok {
		return
	}
	r.mu.Lock()
	defer r.mu.Unlock()
	r.stato.Dispositivi = append(r.stato.Dispositivi, d)
	sort.Slice(r.stato.Dispositivi, func(i, j int) bool {
		a, _ := netip.ParseAddr(r.stato.Dispositivi[i].IP)
		b, _ := netip.ParseAddr(r.stato.Dispositivi[j].IP)
		return a.Less(b)
	})
}

// leggi scarica l'inizio di una pagina del dispositivo (basta per riconoscerla).
func leggi(ip, percorso string) (int, []byte) {
	for giro := range 2 { // un ESP occupato può rifiutare il primo collegamento
		resp, err := cliente.Get("http://" + ip + percorso)
		if err != nil {
			if giro == 0 {
				time.Sleep(400 * time.Millisecond)
			}
			continue
		}
		b, _ := io.ReadAll(io.LimitReader(resp.Body, 16<<10))
		resp.Body.Close()
		return resp.StatusCode, b
	}
	return 0, nil
}

func riconosci(ip string) (Dispositivo, bool) {
	d := Dispositivo{IP: ip, Wifi: true}
	codice, b := leggi(ip, "/enh.json")
	if codice == 0 {
		return d, false
	}
	var a struct {
		Enh int `json:"enh"`
		Dispositivo
	}
	if codice == 200 && json.Unmarshal(b, &a) == nil && a.Enh > 0 && tipoNoto(a.Tipo) {
		a.Dispositivo.IP = ip
		if !nomeLocale.MatchString(a.Indirizzo) { // finisce in un collegamento della pagina
			a.Indirizzo = ""
		}
		return a.Dispositivo, true
	}

	// firmware di prima di /enh.json
	_, b = leggi(ip, "/")
	var h struct{ Ruolo, Mac, Firmware string }
	switch {
	case bytes.Contains(b, []byte(`"ruolo":"hmi"`)) && json.Unmarshal(b, &h) == nil:
		d.Tipo, d.Mac, d.Versione = "hmi", h.Mac, h.Firmware
	case bytes.Contains(b, []byte("<title>Stampante 3D</title>")):
		var s struct{ Id, Versione string }
		_, b = leggi(ip, "/api/stato")
		if json.Unmarshal(b, &s) != nil || !strings.HasPrefix(s.Id, "STAMPANTE-USB") {
			return d, false
		}
		d.Tipo, d.Versione = "stampante", s.Versione
	case bytes.Contains(b, []byte("<title>Telecamera</title>")), bytes.Contains(b, []byte("<title>WiFi della telecamera</title>")):
		codice, b = leggi(ip, "/api/stato")
		var s struct {
			Wifi  *bool
			Audio *json.RawMessage
		}
		switch {
		case codice == 401 && bytes.Contains(b, []byte("chiave")):
			d.Chiusa = true
		case codice == 200 && json.Unmarshal(b, &s) == nil && s.Wifi != nil:
			d.Wifi = *s.Wifi
		default:
			return d, false
		}
		d.Tipo = "camera"
		if s.Audio != nil {
			d.Tipo = "citofono"
		}
	case bytes.Contains(b, []byte("<title>Casa</title>")) && bytes.Contains(b, []byte("applicaTema")):
		d.Tipo = "rete"
	default:
		return d, false
	}
	return d, true
}

func tipoNoto(t string) bool {
	switch t {
	case "rete", "camera", "citofono", "stampante", "hmi":
		return true
	}
	return false
}

// retiLocali: le reti IPv4 private di questo computer e i suoi indirizzi (niente VPN tipo Tailscale, 100.64/10).
func retiLocali() (reti []netip.Prefix, indirizzi []netip.Addr) {
	schede, _ := net.Interfaces()
	visti := map[netip.Prefix]bool{}
	for _, s := range schede {
		if s.Flags&net.FlagUp == 0 || s.Flags&(net.FlagLoopback|net.FlagPointToPoint) != 0 {
			continue
		}
		// reti interne di macchine virtuali e contenitori: lì non ci sono dispositivi
		if n := strings.ToLower(s.Name); strings.HasPrefix(n, "docker") || strings.HasPrefix(n, "br-") ||
			strings.HasPrefix(n, "veth") || strings.HasPrefix(n, "virbr") || strings.HasPrefix(n, "vethernet (") {
			continue
		}
		lista, _ := s.Addrs()
		for _, a := range lista {
			p, err := netip.ParsePrefix(a.String())
			if err != nil || !p.Addr().Is4() || !p.Addr().IsPrivate() {
				continue
			}
			indirizzi = append(indirizzi, p.Addr())
			if 1<<(32-p.Bits()) > maxHost {
				p = netip.PrefixFrom(p.Addr(), 24)
			}
			p = p.Masked()
			if !visti[p] {
				visti[p] = true
				reti = append(reti, p)
			}
		}
	}
	return
}

// elencoHost: tutti gli indirizzi delle reti, senza quello di rete e il broadcast.
func elencoHost(reti []netip.Prefix) (host []netip.Addr) {
	for _, p := range reti {
		n := 1 << (32 - p.Bits())
		ip := p.Addr().Next()
		for i := 1; i < n-1; i++ {
			host = append(host, ip)
			ip = ip.Next()
		}
	}
	return
}

// mdns chiede chi offre il servizio dei nostri dispositivi dalla scheda di rete con indirizzo ip.
func (r *Ricerca) mdns(ctx context.Context, ip netip.Addr, reti []netip.Prefix) {
	gruppo := &net.UDPAddr{IP: net.IPv4(224, 0, 0, 251), Port: 5353}
	c, err := apriMdns(ip, gruppo)
	if err != nil {
		return
	}
	defer c.Close()
	domanda := domandaMdns(servizio)
	var wg sync.WaitGroup
	defer wg.Wait()
	buf := make([]byte, 9000)
	for range 3 {
		c.WriteToUDP(domanda, gruppo)
		c.SetReadDeadline(time.Now().Add(time.Second))
		for ctx.Err() == nil {
			n, da, err := c.ReadFromUDPAddrPort(buf)
			if err != nil {
				break
			}
			// solo risposte (bit QR) che parlano del nostro servizio, da un indirizzo della nostra rete
			if n < 12 || buf[2]&0x80 == 0 || !bytes.Contains(bytes.ToLower(buf[:n]), []byte(strings.SplitN(servizio, ".", 2)[0])) {
				continue
			}
			a := da.Addr().Unmap()
			for _, p := range reti {
				if p.Contains(a) {
					wg.Add(1)
					go func() {
						defer wg.Done()
						r.controlla(a.String())
					}()
					break
				}
			}
		}
	}
}

// apriMdns: di solito una porta qualsiasi (la risposta torna solo a noi e Windows non chiede permessi). Su Linux i
// firewall comuni (ufw) scartano quelle risposte ma lasciano passare la porta 5353: lì si usa quella, se si può.
func apriMdns(ip netip.Addr, gruppo *net.UDPAddr) (*net.UDPConn, error) {
	if runtime.GOOS == "linux" {
		schede, _ := net.Interfaces()
		for _, s := range schede {
			lista, _ := s.Addrs()
			for _, a := range lista {
				if p, err := netip.ParsePrefix(a.String()); err == nil && p.Addr() == ip {
					if c, err := net.ListenMulticastUDP("udp4", &s, gruppo); err == nil {
						return c, nil
					}
				}
			}
		}
	}
	return net.ListenUDP("udp4", &net.UDPAddr{IP: ip.AsSlice()})
}

// domandaMdns prepara una domanda PTR per un servizio.
func domandaMdns(nome string) []byte {
	b := binary.BigEndian.AppendUint16(nil, 0x454E) // id qualsiasi
	for _, v := range []uint16{0, 1, 0, 0, 0} {     // opzioni, 1 domanda, nessun altro record
		b = binary.BigEndian.AppendUint16(b, v)
	}
	for _, p := range strings.Split(nome, ".") {
		b = append(b, byte(len(p)))
		b = append(b, p...)
	}
	return append(b, 0, 0, 12, 0, 1) // fine nome, PTR, IN
}
