package main

import (
	"context"
	"net"
	"net/http"
	"net/http/httptest"
	"net/netip"
	"os"
	"sync/atomic"
	"testing"
)

// finto fa rispondere a qualsiasi indirizzo un dispositivo di prova (percorso → codice e testo).
func finto(t *testing.T, risposte map[string]string, codici map[string]int) {
	s := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, q *http.Request) {
		b, ok := risposte[q.URL.Path]
		if !ok {
			b = risposte["*"]
		}
		if c := codici[q.URL.Path]; c != 0 {
			w.WriteHeader(c)
		} else if !ok && b == "" {
			w.WriteHeader(404)
		}
		w.Write([]byte(b))
	}))
	tr := cliente.Transport
	cliente.Transport = &http.Transport{DisableKeepAlives: true, DialContext: func(c context.Context, r, _ string) (net.Conn, error) {
		return net.Dial(r, s.Listener.Addr().String())
	}}
	t.Cleanup(func() { cliente.Transport = tr; s.Close() })
}

func TestRiconosci(t *testing.T) {
	cam := "<title>Telecamera</title>"
	prove := []struct {
		nome     string
		risposte map[string]string
		codici   map[string]int
		ok       bool
		vuole    Dispositivo
	}{
		{"nuovo", map[string]string{"/enh.json": `{"enh":1,"tipo":"camera","nome":"Giardino","mac":"AA","versione":"v","chiusa":true,"wifi":true,"ip":"6.6.6.6","indirizzo":"esp-now-home-cam-a1b2.local"}`}, nil, true,
			Dispositivo{Tipo: "camera", Nome: "Giardino", Mac: "AA", Versione: "v", Chiusa: true, Wifi: true, Indirizzo: "esp-now-home-cam-a1b2.local"}},
		{"nuovo da configurare", map[string]string{"/enh.json": `{"enh":1,"tipo":"citofono","wifi":false}`}, nil, true, Dispositivo{Tipo: "citofono"}},
		{"indirizzo inventato", map[string]string{"/enh.json": `{"enh":1,"tipo":"camera","wifi":true,"indirizzo":"evil.com/x.local"}`}, nil, true, Dispositivo{Tipo: "camera", Wifi: true}},
		{"tipo inventato", map[string]string{"/enh.json": `{"enh":1,"tipo":"<b>"}`}, nil, false, Dispositivo{}},
		{"telecamera vecchia libera", map[string]string{"*": cam, "/api/stato": `{"wifi":true}`}, nil, true, Dispositivo{Tipo: "camera", Wifi: true}},
		{"telecamera vecchia abbinata", map[string]string{"*": cam, "/api/stato": "chiave non valida"}, map[string]int{"/api/stato": 401}, true, Dispositivo{Tipo: "camera", Wifi: true, Chiusa: true}},
		{"telecamera vecchia da configurare", map[string]string{"*": "<title>WiFi della telecamera</title>", "/api/stato": `{"wifi":false}`}, nil, true, Dispositivo{Tipo: "camera"}},
		{"citofono vecchio", map[string]string{"*": cam, "/api/stato": `{"wifi":true,"audio":{"ok":true}}`}, nil, true, Dispositivo{Tipo: "citofono", Wifi: true}},
		{"telecamera di altri", map[string]string{"/": cam}, nil, false, Dispositivo{}},
		{"router", map[string]string{"*": "<title>Login</title>"}, nil, false, Dispositivo{}},
	}
	for _, p := range prove {
		t.Run(p.nome, func(t *testing.T) {
			finto(t, p.risposte, p.codici)
			d, ok := riconosci("192.168.9.9")
			p.vuole.IP = "192.168.9.9"
			if ok != p.ok || ok && d != p.vuole {
				t.Fatalf("trovato %+v %v, atteso %+v %v", d, ok, p.vuole, p.ok)
			}
		})
	}
}

func TestElencoHost(t *testing.T) {
	h := elencoHost([]netip.Prefix{netip.MustParsePrefix("192.168.1.0/24")})
	if len(h) != 254 || h[0].String() != "192.168.1.1" || h[253].String() != "192.168.1.254" {
		t.Fatal(len(h), h[0], h[len(h)-1])
	}
}

func TestServer(t *testing.T) {
	var u atomic.Int64
	h := server(&Ricerca{}, "127.0.0.1:5", "abc", &u, make(chan struct{}, 1))
	for _, p := range []struct {
		host, via string
		codice    int
	}{
		{"127.0.0.1:5", "/abc/", 200}, {"127.0.0.1:5", "/abc/stato", 200}, {"127.0.0.1:5", "/", 404}, {"127.0.0.1:5", "/stato", 404},
		{"cattivo.example:5", "/abc/stato", 403}, {"127.0.0.1:5", "/abc/foto/192.168.1.1", 404}, {"127.0.0.1:5", "/abc/chiudi", 405},
	} {
		q := httptest.NewRequest("GET", "http://"+p.host+p.via, nil)
		w := httptest.NewRecorder()
		prima := u.Load()
		h.ServeHTTP(w, q)
		if w.Code != p.codice {
			t.Errorf("%s%s: %d invece di %d", p.host, p.via, w.Code, p.codice)
		}
		if p.codice == 403 && u.Load() != prima {
			t.Error("una richiesta rifiutata tiene aperto il programma")
		}
	}
}

// Un dispositivo finto che risponde alla domanda mDNS da qui: la domanda deve essere ben formata.
func TestDomandaMdns(t *testing.T) {
	b := domandaMdns(servizio)
	if string(b[12:]) != "\x0d_esp-now-home\x04_tcp\x05local\x00\x00\x0c\x00\x01" || b[5] != 1 {
		t.Fatalf("%q", b)
	}
}

// Con CASA=1: prova vera in rete con il servizio http, che i dispositivi annunciano anche con i firmware di prima.
func TestMdnsInCasa(t *testing.T) {
	if os.Getenv("CASA") == "" {
		t.Skip("solo con CASA=1")
	}
	servizio = "_http._tcp.local"
	defer func() { servizio = "_esp-now-home._tcp.local" }()
	r := &Ricerca{visti: map[string]bool{}}
	reti, ind := retiLocali()
	for _, ip := range ind {
		r.mdns(context.Background(), ip, reti)
	}
	if len(r.stato.Dispositivi) == 0 {
		t.Fatal("nessuna risposta mDNS")
	}
	t.Log(len(r.visti), r.stato.Dispositivi)
}
