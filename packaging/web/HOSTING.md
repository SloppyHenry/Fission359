<!-- SPDX-FileCopyrightText: Fission359 contributors -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# Fission359 im Browser selbst hosten

Die Browser-Version rechnet vollständig im Browser der Besucher. Der Server liefert nur feste Dateien aus:
`index.html`, `qtloader.js`, `fission359.js`, `fission359.wasm` (rund 80 MB, gepackt rund ein Viertel davon).
Es gibt kein Konto, keine Datenbank und keine Berechnung auf dem Server.

## Was der Server können muss

| Punkt | Warum |
|---|---|
| Header `Cross-Origin-Opener-Policy: same-origin` und `Cross-Origin-Embedder-Policy: require-corp` | Ohne sie gibt der Browser kein `SharedArrayBuffer` frei, die Threads des Programms starten nicht. |
| **HTTPS** (oder `localhost`) | Dieselbe Freigabe gibt es nur in einem „sicheren Kontext“. Über `http://rechnername` startet das Programm nicht. |
| `Content-Type: application/wasm` für `.wasm` | Sonst lehnt der Browser das Programm ab oder lädt es langsamer. |
| Kompression (gzip oder Brotli) | Spart rund drei Viertel der Ladezeit. Das Paket enthält fertige `.gz`-Dateien. |

## Weg 1: Docker (empfohlen)

Das Paket `fission359-web-selfhost.tar.gz` stammt aus der CI (Artefakt `fission359-web-selfhost` eines Laufs auf `main`) oder
aus `scripts/web build && scripts/web package`.

```bash
tar -xzf fission359-web-selfhost.tar.gz
cd fission359-web-selfhost
docker build -t fission359-web .
docker run -d --name fission359-web --restart unless-stopped -p 8359:8080 fission359-web
```

Danach läuft die Seite auf Port 8359 (nur HTTP). Für den Zugriff von anderen Rechnern einen Reverse-Proxy mit HTTPS davorsetzen,
z. B. Caddy:

```
fission.example.org {
    reverse_proxy 127.0.0.1:8359
}
```

Die Header kommen vom Container und werden vom Proxy durchgereicht.

## Weg 2: vorhandener nginx

Den Inhalt von `page/` in ein Verzeichnis legen und `nginx.conf` aus dem Paket als Vorlage nehmen (Port, `root` und `server_name`
anpassen, HTTPS wie gewohnt ergänzen). Wichtig: `add_header` in einem `location`-Block ersetzt alle Header des `server`-Blocks,
deshalb stehen alle im `location`-Block.

## Weg 3: andere Server

Jeder Server geht, der die drei Header setzt und `.wasm` richtig auszeichnet. Caddy allein:

```
fission.example.org {
    root * /srv/fission359
    encode gzip zstd
    header Cross-Origin-Opener-Policy same-origin
    header Cross-Origin-Embedder-Policy require-corp
    header Cross-Origin-Resource-Policy same-origin
    file_server
}
```

## Ausprobieren ohne HTTPS

Nur zum Testen im eigenen Netz: über einen SSH-Tunnel gilt die Seite als `localhost` und damit als sicher.

```bash
ssh -N -L 8359:127.0.0.1:8359 <rechner>
```

Dann `http://localhost:8359` öffnen.

## Prüfen

```bash
curl -sI http://localhost:8359/fission359.wasm | grep -iE 'content-type|cross-origin'
```

Erwartet: `application/wasm`, `same-origin`, `require-corp`. Im Browser zeigt die Konsole „start time:“, sobald das Programm läuft.

## Browser

Aktuelles Chrome, Edge oder Firefox, Safari ab 17. WebGL 2 muss verfügbar sein.

## Lizenz

Fission359 steht unter GPL-3.0-or-later (Datei `LICENSE` im Paket), ebenso die mitgelieferte Qt-Ausgabe. Wer die Seite
öffentlich anbietet, verweist auf den Quelltext (das GitHub-Repository).
