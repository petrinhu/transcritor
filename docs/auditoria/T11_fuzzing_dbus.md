# T11 — Fuzzing do DBus FakeInput (InjetorTexto) — W4

**Data:** 2026-05-30
**Componente:** `InjetorTexto` (Middleware, ID-40) — injeção de texto via `org.kde.KWin.FakeInput`
**Harness:** `tests/fuzz_injetor_texto.cpp` (libFuzzer / AFL++)
**Categoria:** Robustez de entrada não confiável + guardrail de segurança operacional
**Veredicto:** **Harness criado e SEGURO para CI.** Smoke compilou limpo e rodou sem crash sob ASAN+UBSAN. Guardrail fail-secure validado.

---

## 1. Contexto e ameaça

`InjetorTexto`, quando o backend `org.kde.KWin.FakeInput` está **vivo**, envia `Ctrl+V`
sintético (keycodes evdev) para a **janela ativa** do compositor Wayland. Fuzzar esse
caminho com bytes aleatórios numa sessão real é inaceitável:

- KeyPress/KeyRelease arbitrários chegam na janela em foco do usuário (campos abertos,
  terminais, navegadores) → **inserção de lixo em formulários, atalhos destrutivos
  disparados, possível crash de apps de terceiros**.
- O conteúdo colado entra no clipboard (mesmo com mitigação) → **poluição do histórico**.

A função sob teste tem dois caminhos:

| Estado do backend | `disponivel()` | `injetarTexto()` faz |
|---|---|---|
| FakeInput ausente (CI sem session bus) | `false` | retorna cedo (no-op), **não toca DBus** |
| FakeInput vivo (sessão KDE) | `true` | cola via clipboard + Ctrl+V real |

O fuzzing seguro exercita **apenas** o primeiro caminho (decode de bytes → `QString`,
guarda de string vazia, no-op sem backend) + a robustez do destrutor.

---

## 2. Guardrail de segurança (fail-secure)

O harness implementa **defense in depth** em duas camadas:

### Camada 1 — guardrail no topo de cada iteração (defesa primária)

```cpp
InjetorTexto sonda;
if (sonda.disponivel())   // backend vivo → digitaria na janela ativa
    return 0;             // ABORTA antes de decodificar qualquer byte
```

Roda **antes** de tocar nos dados do fuzzer. Se o binário for executado por engano numa
sessão com FakeInput vivo, **nenhum byte aleatório alcança o caminho de injeção** — cada
iteração aborta imediatamente. É a regra **fail-secure**: na dúvida, negar a ação.

### Camada 2 — invariante do próprio `InjetorTexto`

Mesmo que o guardrail fosse removido, `injetarTexto()` checa `m_dbusDisponivel` e retorna
cedo quando o backend está ausente, sem acessar o DBus. O harness depende da Camada 1; a
Camada 2 é a rede de segurança do componente.

---

## 3. Achado relevante do smoke (importante para CI)

> **`QT_QPA_PLATFORM=offscreen` SOZINHO NÃO torna o fuzz seguro.**

Validado empiricamente nesta máquina (sessão KDE/Wayland ativa):

| Ambiente | `disponivel()` | Seguro p/ fuzz? |
|---|---|---|
| Sessão real (Wayland viva) | `true` (FakeInput vivo) | guardrail aborta → seguro por design |
| `QT_QPA_PLATFORM=offscreen` apenas | **`true`** (FakeInput ainda vivo) | guardrail aborta; **decode NÃO é coberto** |
| Sem session bus do KWin (`DBUS_SESSION_BUS_ADDRESS` inexistente) | `false` | **sim — caminho de sanitização coberto** |

**Causa:** a plataforma `offscreen` do Qt afeta só o **display**; o **DBus session bus**
continua acessível, então o `QDBusInterface` do FakeInput permanece válido. Para
`disponivel()==false` é preciso que **não haja session bus do KWin** — situação natural
num runner de CI sem sessão de desktop, ou forçada apontando o DBus para um socket
inexistente.

Isto está documentado no cabeçalho do harness para evitar que alguém rode o fuzzer
"em offscreen" na própria máquina achando que cobre o decode (na verdade só o guardrail
roda) — ou pior, sem o guardrail, injetaria de verdade.

---

## 4. Como executar de forma segura

### 4.1 CI / headless (recomendado)

Runner sem sessão de desktop já tem `disponivel()==false`. Forçando explicitamente:

```bash
env -u WAYLAND_DISPLAY -u DISPLAY \
    DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent \
    QT_QPA_PLATFORM=offscreen \
    ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 \
    ./fuzz_injetor_texto -runs=100000 -close_fd_mask=3
```

`ASAN_OPTIONS=detect_leaks=0`: singletons globais do Qt geram falsos-positivos de leak
ao encerrar; desabilitar o leak-check-on-exit evita ruído (não afeta detecção de UAF /
heap-overflow durante a execução). `-close_fd_mask=3` silencia stdout/stderr do alvo.

### 4.2 Caminho de injeção REAL com FakeInput (NUNCA na sessão de trabalho)

Para exercitar a injeção de verdade (fora do escopo seguro deste harness), use um
compositor **descartável e isolado**, jamais a sessão real:

```bash
# KWin/Weston headless dentro de container com XDG_RUNTIME_DIR próprio,
# ou X virtual descartável:
DISPLAY=:99 xvfb-run -a ./fuzz_injetor_texto
```

Mesmo aí o guardrail aborta — para fuzzar a injeção real seria necessário **remover
conscientemente o guardrail** e aceitar que os eventos sintéticos vão para a janela
ativa **daquele compositor descartável**, isolado em container/namespace com
`XDG_RUNTIME_DIR` e session bus próprios. Não é o objetivo de T11.

---

## 5. Resultado do smoke

Compilação manual (o harness **não** está no CMakeLists, igual a `fuzz_leitor.cpp`):

```bash
/usr/lib64/qt6/libexec/moc include/middleware/injetor_texto.hpp -o build/moc_injetor_texto.cpp

clang++ -std=c++23 -g -O1 -fsanitize=fuzzer,address,undefined \
    -Iinclude $(pkg-config --cflags Qt6Core Qt6Gui Qt6DBus) \
    tests/fuzz_injetor_texto.cpp src/middleware/injetor_texto.cpp \
    build/moc_injetor_texto.cpp \
    $(pkg-config --libs Qt6Core Qt6Gui Qt6DBus) \
    -o build/fuzz_injetor_texto
```

| Etapa | Resultado |
|---|---|
| Toolchain | clang 22.1.6, Qt 6.11.1, libclang_rt.fuzzer presente |
| `moc` do `Q_OBJECT` | OK (90 linhas) |
| Compilação (libFuzzer + ASAN + UBSAN) | **exit 0, sem warnings** |
| Binário | gerado (~3,6 MB instrumentado) |
| Smoke — sessão real (guardrail) | 3.000 runs, `cov: 50`, **sem crash** — guardrail abortou toda iteração (decode não alcançado, **zero efeito colateral**) |
| Smoke — sem session bus (sanitização) | 20.000 runs, `cov: 64` (+14 edges = decode + no-op + destrutor), **sem crash** sob ASAN+UBSAN |

A diferença de cobertura (50 vs 64 edges) é a evidência objetiva de que o guardrail
desvia a execução **antes** do código de injeção quando o backend está vivo, e que o
caminho de sanitização só roda quando é seguro.

Artefatos de build do smoke foram movidos para a lixeira; apenas o harness e este
relatório foram adicionados ao repositório.

---

## 6. Cobertura e limitações

**Coberto:**
- Decode de bytes arbitrários → `QString` via `fromUtf8` (inclui UTF-8 malformado → U+FFFD).
- Guarda de string vazia (`isEmpty`) e caminho de no-op sem backend.
- Robustez do construtor/destrutor sob repetição (sem UAF/overflow detectados).

**Não coberto (por design / fora de escopo seguro):**
- Caminho de `colarViaClipboard` + `enviarTecla` com DBus real — exige compositor
  descartável e remoção do guardrail; risco operacional não justificado para T11.
- A invariante "`m_clipboardBackup` limpo após o ciclo" é garantida por design
  (destrutor restaura/limpa; sem backend nenhum backup é capturado). Como o membro é
  privado, a verificação funcional dos guards vive em `tests/test_injetor_texto.cpp`.

---

## 7. Veredicto

- **Harness criado:** `tests/fuzz_injetor_texto.cpp`.
- **Guardrails implementados:** guardrail fail-secure no topo (`disponivel()==true` →
  abort imediato) + invariante do componente como rede de segurança.
- **Seguro para CI:** sim — com session bus do KWin ausente (estado natural de runner),
  exercita só a sanitização, sem tocar o DBus real. Smoke sem crash sob ASAN+UBSAN.
- **Sem alteração no CMakeLists** (compilação manual documentada), conforme escopo W4 T11.

**Ação recomendada (TODO):** ao integrar fuzzing contínuo no CI, criar job dedicado que
remova `DBUS_SESSION_BUS_ADDRESS`/`WAYLAND_DISPLAY` e fixe `QT_QPA_PLATFORM=offscreen`
antes de invocar este harness, com corpus seed de textos médicos PT-BR (acentos,
dead-keys) para maximizar cobertura do decode.
