# T09 — Nmap: zero portas abertas (100% local)

**Onda:** W4 | **Data:** 2026-05-30 | **Executor:** security-engineer
**Objetivo:** Confirmar que o binário `transcritor` é 100% offline/local — não abre
porta TCP/UDP, não embute servidor HTTP nem listener de rede.
**Categoria:** Hardening / Attack Surface Reduction — defesa do princípio *zero-cloud*
do CONTRACT.md (100% offline, sem APIs externas).

---

## Veredicto

> ## ✅ PASS — o transcritor NÃO abre nenhuma porta de rede.
>
> Nenhuma das portas em escuta na máquina pertence ao binário `transcritor`.
> O código não contém **nenhuma** classe de servidor (`QTcpServer`, `QHttpServer`,
> `QLocalServer`, `QUdpSocket`, `QWebSocketServer`, `QSslServer`) em nenhuma camada,
> incluindo os testes. O binário compilado (`build/transcritor`) não referencia
> nenhum símbolo de listener.

**Ressalva (não bloqueante):** o app usa rede **outbound** (cliente HTTPS de
saída) para baixar modelos do HuggingFace via `QNetworkAccessManager::get()`.
Isso é **conexão de saída sob ação do usuário no Wizard**, não escuta de rede — não
abre porta e é compatível com o modelo zero-cloud (download de modelos é a única
exceção documentada no CONTRACT.md). Detalhado na seção "Superfície outbound".

---

## 1. Scan nmap

### 1.1 TCP connect scan — todas as portas (`nmap -sT -p 1-65535 localhost`)

```
Not shown: 65526 closed tcp ports (conn-refused)
PORT      STATE SERVICE
22/tcp    open  ssh
631/tcp   open  ipp
5355/tcp  open  llmnr
6379/tcp  open  redis
11470/tcp open  unknown
12470/tcp open  unknown
23519/tcp open  unknown
27500/tcp open  unknown
45315/tcp open  unknown
```

9 portas abertas no host. **Atribuição de cada uma ao processo/serviço dono**
(via `ss -tlnpe`, lendo o `cgroup`/`uid` de cada socket — fonte definitiva):

| Porta | Bind | Serviço (cgroup / processo) | É do transcritor? |
|------:|------|------------------------------|:---:|
| 22 | `0.0.0.0` / `[::]` | `sshd` (SSH do SO) | ❌ |
| 631 | `127.0.0.1` / `[::1]` | `cups.service` (impressão IPP, loopback) | ❌ |
| 5355 | `0.0.0.0` / `[::]` | `systemd-resolved.service` (LLMNR, uid:193) | ❌ |
| 6379 | `127.0.0.1` / `[::1]` | `valkey.service` (Redis/Valkey, uid:962, loopback) | ❌ |
| 11470 | `*` | `node` PID 2304469 — **Stremio** (`/app/opt/stremio/server.js`) | ❌ |
| 12470 | `*` | `node` PID 2304469 — **Stremio** | ❌ |
| 23519 | `127.0.0.1` | `idrive --cdp-server` PID 335853 (IDrive backup, loopback) | ❌ |
| 27500 | `0.0.0.0` | `passim.service` (uid:972, cache LAN do fwupd) | ❌ |
| 45315 | `127.0.0.1` | `containerd.service` (runtime de containers, loopback) | ❌ |

Nenhuma linha corresponde ao transcritor. As portas são de serviços do SO
(sshd, cups, systemd-resolved, containerd, passim/fwupd) e de aplicações de
terceiros não relacionadas (Stremio/node, IDrive, Valkey).

### 1.2 UDP scan (`nmap -sU --top-ports 100 localhost`)

```
You requested a scan type which requires root privileges.
QUITTING!
```

O scan UDP do nmap exige `root` (envio de pacotes raw). O ambiente **não tem sudo
sem senha** (`SUDO_PRECISA_SENHA`) e, por se tratar de auditoria read-only, **não foi
elevado privilégio**. Em vez disso, a verificação UDP foi feita por leitura direta
da tabela de sockets do kernel (`ss -ulnpe`/`ss -tlnpe`), que é equivalente e mais
precisa para *binds locais* (lista todo socket em escuta, com dono). Resultado:
**nenhum socket UDP/TCP em escuta pertence ao transcritor**. Como o binário não
linka nenhuma classe de socket UDP (ver §3), não há superfície UDP a verificar.

> Para re-rodar o UDP com nmap manualmente: `sudo nmap -sU --top-ports 100 localhost`.

---

## 2. Estado do binário

```
$ pgrep -x transcritor → não rodando
```

**O processo `transcritor` NÃO estava em execução durante o scan.** Portanto o scan
de §1 reflete o **ambiente** (host), não um processo vivo do app. Isso, por si só,
não prova nada sobre o app — por isso a evidência decisiva é a análise estática do
código e do binário compilado (§3), que demonstra que o app é incapaz de abrir
porta independentemente de estar rodando.

Binário compilado presente: `build/transcritor` (usado na inspeção de símbolos §3).

---

## 3. Análise de listeners no código (evidência decisiva)

### 3.1 Grep por primitivas de servidor/listener — projeto inteiro

```bash
grep -rniE "QTcpServer|QHttpServer|QLocalServer|QUdpSocket|QWebSocketServer|\
QSslServer|listen\(|::bind|socket\(|grpc|httplib|civetweb|mongoose" \
  src/ include/ tests/ --include="*.cpp" --include="*.hpp" | grep -v build/
```

**Resultado: ZERO arquivos com qualquer classe de servidor** (src, include e tests).
Os únicos matches em buscas amplas foram falsos positivos benignos:
- `thread_pool.hpp:66` → `std::bind(...)` (functional binding, não socket bind).
- `gerenciador_modelos`: `QNetworkAccessManager` (cliente HTTP outbound — ver §4).

### 3.2 Inspeção do binário compilado (`build/transcritor`)

```bash
nm -DC build/transcritor    | grep -iE "QTcpServer|QHttpServer|QLocalServer|listen|::bind"  → (vazio)
strings build/transcritor   | grep -iE "QTcpServer|QHttpServer|QLocalServer|QUdpSocket|QWebSocketServer" → (vazio)
```

O binário **não referencia nenhum símbolo nem string** de classe de servidor. Isso
confirma, no artefato real (não só no fonte), que o app não tem código capaz de
escutar em uma porta.

---

## 4. Superfície de rede outbound (informativo — não é porta aberta)

O app **linka `Qt6::Network`** (`CMakeLists.txt:337`) e usa `QNetworkAccessManager`
em `src/backend/gerenciador_modelos.cpp` para **baixar modelos** (Whisper GGML e
ECAPA-TDNN ONNX) sob ação do Wizard. Características que o mantêm seguro e dentro
do modelo zero-cloud:

- **Apenas saída, nunca escuta:** único método de rede é
  `manager->get(request)` (`gerenciador_modelos.cpp:366`). Não há `post`, `listen`
  nem servidor. Cliente HTTP de saída **não abre porta**.
- **HTTPS-only:** URLs fixas `https://huggingface.co/...`
  (`gerenciador_modelos.cpp:87,90`) — alinhado ao fix **ID-179** (URL https-only,
  commit `9b4382d`). TLS via `libssl.so.3`/`libcrypto.so.3` (cliente).
- **Disparo manual e finito:** download iniciado pelo usuário no Wizard, com hash
  de integridade verificado pós-download (`arquivoHashesLocais`).

> **Recomendação (defense-in-depth, não bloqueante):** como o app só faz
> `GET` para o HuggingFace, considerar (a) validar/pinar o host de download
> contra allowlist explícita (`huggingface.co`) antes do `get()`, e (b) no
> empacotamento final (Flatpak/AppImage), restringir a permissão de rede ao
> mínimo. Itens candidatos a TODO.md, não obrigatórios para este PASS.

---

## 5. Resumo executivo

| Verificação | Resultado |
|---|:---:|
| Portas TCP do transcritor (nmap + `ss -tlnpe`) | **0** ✅ |
| Portas UDP do transcritor (`ss -ulnpe`; nmap UDP requer root) | **0** ✅ |
| Classes de servidor no código (src/include/tests) | **0** ✅ |
| Símbolos de servidor no binário compilado | **0** ✅ |
| Rede outbound (cliente HTTPS p/ download de modelos) | presente, **não abre porta** ✅ |
| **Veredicto T09** | **✅ PASS** |

**Conclusão:** o Transcritor Médico satisfaz o requisito de ser 100% local quanto a
superfície de escuta de rede — não abre nenhuma porta TCP/UDP e não é capaz de
fazê-lo (sem classe de servidor no código nem no binário). A única atividade de
rede é cliente HTTPS de saída para download de modelos, compatível com o modelo
zero-cloud documentado e já endurecida para https-only (ID-179).

---

### Apêndice — comandos executados

```bash
# 1. Scan TCP completo
nmap -sT -p 1-65535 localhost 2>&1 | tail -20
# 2. Scan UDP (requer root — substituído por leitura de sockets do kernel)
nmap -sU --top-ports 100 localhost 2>&1 | tail -20
# 3. Estado do binário
pgrep -x transcritor
# 4. Atribuição definitiva de cada porta ao dono (cgroup/uid)
ss -tlnpe
# 5. Grep de listeners (projeto inteiro, incl. tests)
grep -rniE "QTcpServer|QHttpServer|QLocalServer|QUdpSocket|QWebSocketServer|QSslServer" \
  src/ include/ tests/ --include="*.cpp" --include="*.hpp" | grep -v build/
# 6. Inspeção do binário compilado
nm -DC build/transcritor | grep -iE "QTcpServer|QHttpServer|QLocalServer|listen"
strings build/transcritor | grep -iE "QTcpServer|QHttpServer|QLocalServer|QUdpSocket"
# 7. Método de rede outbound usado
grep -nE "manager->(get|post)|->listen" src/backend/gerenciador_modelos.cpp
```
