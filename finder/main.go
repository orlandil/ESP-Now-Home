// Trova dispositivi — cerca nella rete di casa i dispositivi di ESP-NOW Home che hanno una pagina web (telecamere,
// citofono, stampante 3D, pannelli, ESP rete), anche usati da soli, senza il resto del sistema.
//
// Un solo eseguibile per sistema, niente da installare: apre una paginetta nel browser (server solo su 127.0.0.1) con
// i dispositivi trovati e il tasto per aprirli. Si chiude da solo poco dopo che si è chiusa la pagina.
//
// Con -testo scrive l'elenco nel terminale, senza browser.
//
//	main.go     avvio, server locale, apertura del browser
//	cerca.go    ricerca: mDNS + scansione della rete, riconoscimento dei dispositivi
//	pagina.html la pagina (italiano e inglese)
package main

import (
	"context"
	"crypto/rand"
	_ "embed"
	"encoding/hex"
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/netip"
	"os"
	"os/exec"
	"runtime"
	"sync/atomic"
	"time"
)

//go:embed pagina.html
var pagina []byte

//go:embed simbolo.svg
var simbolo []byte

// La pagina chiede l'elenco di continuo; se tace per tanto è stata chiusa. Le schede in secondo piano rallentano i
// timer fino a uno al minuto: per questo non meno di 3 minuti.
const attesaPagina = 3 * time.Minute

func main() {
	testo := flag.Bool("testo", false, "scrive i dispositivi trovati nel terminale, senza aprire il browser / text output")
	senzaBrowser := flag.Bool("no-browser", false, "non apre il browser, scrive solo l'indirizzo / do not open the browser")
	flag.Parse()

	r := &Ricerca{}
	if *testo {
		r.Esegui(context.Background())
		for _, d := range r.Stato().Dispositivi {
			fmt.Printf("%-10s %-24s http://%s/  %s  %s\n", d.Tipo, d.Nome, d.IP, d.Mac, d.Versione)
		}
		return
	}

	// porta libera qualsiasi, solo da questo computer
	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		fmt.Fprintln(os.Stderr, "Non riesco a partire:", err)
		os.Exit(1)
	}
	b := make([]byte, 16)
	rand.Read(b)
	codice := hex.EncodeToString(b) // nell'indirizzo: le altre pagine aperte nel browser non possono usare il programma
	indirizzo := fmt.Sprintf("http://%s/%s/", l.Addr(), codice)

	var ultima atomic.Int64
	ultima.Store(time.Now().UnixNano())
	fine := make(chan struct{}, 1)
	go r.Esegui(context.Background())
	go func() {
		if err := http.Serve(l, server(r, l.Addr().String(), codice, &ultima, fine)); err != nil {
			fmt.Fprintln(os.Stderr, err)
		}
	}()

	fmt.Println(indirizzo)
	if !*senzaBrowser {
		if err := apriBrowser(indirizzo); err != nil {
			fmt.Println("Apri questo indirizzo nel browser / open this address in the browser:", indirizzo)
		}
	}
	for {
		select {
		case <-fine:
			time.Sleep(300 * time.Millisecond) // il tempo di mandare la risposta
			return
		case <-time.After(5 * time.Second):
			if time.Since(time.Unix(0, ultima.Load())) > attesaPagina {
				return
			}
		}
	}
}

func server(r *Ricerca, host, codice string, ultima *atomic.Int64, fine chan struct{}) http.Handler {
	m := http.NewServeMux()
	base := "/" + codice + "/"
	m.HandleFunc("GET "+base+"{$}", func(w http.ResponseWriter, _ *http.Request) {
		w.Header().Set("Content-Type", "text/html; charset=utf-8")
		w.Write(pagina)
	})
	m.HandleFunc("GET "+base+"simbolo.svg", func(w http.ResponseWriter, _ *http.Request) {
		w.Header().Set("Content-Type", "image/svg+xml")
		w.Write(simbolo)
	})
	m.HandleFunc("GET "+base+"stato", func(w http.ResponseWriter, _ *http.Request) {
		w.Header().Set("Content-Type", "application/json")
		json.NewEncoder(w).Encode(r.Stato())
	})
	m.HandleFunc("POST "+base+"cerca", func(w http.ResponseWriter, _ *http.Request) {
		go r.Esegui(context.Background())
		w.WriteHeader(http.StatusNoContent)
	})
	m.HandleFunc("POST "+base+"chiudi", func(w http.ResponseWriter, _ *http.Request) {
		w.WriteHeader(http.StatusNoContent)
		select {
		case fine <- struct{}{}:
		default:
		}
	})
	// anteprima: solo dalle telecamere trovate (il browser non deve chiamare da solo indirizzi della rete di casa)
	m.HandleFunc("GET "+base+"foto/{ip}", func(w http.ResponseWriter, q *http.Request) {
		ip, err := netip.ParseAddr(q.PathValue("ip"))
		if err != nil || !r.ConFoto(ip.String()) {
			http.NotFound(w, q)
			return
		}
		resp, err := cliente.Get("http://" + ip.String() + "/foto.jpg")
		if err != nil {
			http.Error(w, "", http.StatusBadGateway)
			return
		}
		defer resp.Body.Close()
		if resp.StatusCode != http.StatusOK {
			http.Error(w, "", http.StatusBadGateway)
			return
		}
		w.Header().Set("Content-Type", "image/jpeg")
		io.Copy(w, io.LimitReader(resp.Body, 4<<20))
	})
	return http.HandlerFunc(func(w http.ResponseWriter, q *http.Request) {
		if q.Host != host { // un nome di dominio che punta a 127.0.0.1 non entra
			http.Error(w, "", http.StatusForbidden)
			return
		}
		w.Header().Set("Cache-Control", "no-store")
		w.Header().Set("Referrer-Policy", "no-referrer") // il codice non va ai dispositivi aperti dalla pagina
		w.Header().Set("X-Content-Type-Options", "nosniff")
		m.ServeHTTP(w, q)
		if len(q.URL.Path) >= len(base) && q.URL.Path[:len(base)] == base {
			ultima.Store(time.Now().UnixNano())
		}
	})
}

func apriBrowser(u string) error {
	switch runtime.GOOS {
	case "windows":
		return exec.Command("rundll32", "url.dll,FileProtocolHandler", u).Start()
	case "darwin":
		return exec.Command("open", u).Start()
	}
	return exec.Command("xdg-open", u).Start()
}
