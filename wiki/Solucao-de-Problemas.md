# Solução de problemas (troubleshooting)

> **Tipo:** How-to · **Público:** desenvolvedores e administradores

Receitas para os problemas mais comuns ao rodar ou desenvolver o Transcritor Médico.
Cada item descreve o sintoma, a causa provável e o que fazer.

[← Voltar ao Home](Home)

---

## Keystore / keyring indisponível

**Sintoma:** o app reclama que não consegue acessar a chave-mestra, ou trava no boot
ao tentar ler o keystore.

**Causa:** a chave-mestra vive no keystore do SO (Secret Service / KWallet via
QtKeychain). Se o keyring estiver bloqueado, ausente ou o daemon não estiver rodando,
a leitura falha. O acesso é I/O via D-Bus e pode demorar - por isso há **timeout de
guarda** para não travar o boot.

**O que fazer:**

1. Confirme que está em uma **sessão KDE Plasma logada** (o keyring é destrancado pelo
   login).
2. Verifique se o serviço de carteira está ativo (KWallet/`kwalletd6` ou Secret
   Service/`ksecretd`).
3. O app distingue por tipo de erro: **"não existe"** (vai migrar/gerar a chave) é
   diferente de **"indisponível/bloqueado"** (NÃO gera chave nova, para não criar um
   banco novo e perder acesso ao antigo). Se vir "indisponível", **não** force a
   criação - destranque o keyring e tente de novo.

> **Importante:** nunca habilite um *fallback inseguro* que regrave a chave em texto
> claro. Isso anula todo o modelo de criptografia (ver
> [Segurança e LGPD](Seguranca-e-LGPD)).

---

## Sem GPU / Vulkan (inferência lenta)

**Sintoma:** transcrição lenta; a barra de status mostra backend "CPU".

**Causa:** o backend GPU (Vulkan) do whisper.cpp não está disponível - driver ausente,
GPU sem suporte, ou `glslc`/headers Vulkan ausentes no build.

**O que fazer:**

1. O app **degrada para CPU automaticamente** (1 thread STT; latência maior). Isso é
   esperado e funcional.
2. Para acelerar, instale os pacotes Vulkan e o `glslc` (ver [Instalação](Instalacao))
   e recompile em **Release**.
3. Em modelos grandes (`medium`, `large-v3`), prefira CPU apenas se não houver VRAM
   suficiente; o SetupWizard mostra o requisito de VRAM por engine/modelo.

---

## Microfone não detectado

**Sintoma:** a lista de dispositivos do wizard está vazia, ou nada é capturado.

**Causa:** o Qt registra os plugins de áudio apenas com um `QCoreApplication` ativo;
em ambiente sem servidor de áudio (ou headless), a lista de entradas vem vazia.

**O que fazer:**

1. Rode o app em uma sessão gráfica normal (não headless).
2. Confirme que o PipeWire/PulseAudio está ativo e que há um dispositivo de entrada no
   sistema (teste no KDE → Configurações de Áudio).
3. Use o **teste de áudio ao vivo** na página de Áudio do SetupWizard para validar a
   captura antes de prosseguir.

---

## Injeção de texto não funciona (Wayland)

**Sintoma:** a transcrição não é escrita no prontuário/aplicativo de destino.

**Causa:** a injeção usa DBus `org.kde.KWin.FakeInput`, que exige **KWin (KDE Plasma
Wayland)** vivo e a etapa de `authenticate()` na conexão. Fora do KWin (ou em CI
headless), o backend fica indisponível.

**O que fazer:**

1. Confirme que está em **KDE Plasma 6 em Wayland** (não X11, não outro compositor).
2. A abordagem é **clipboard + Ctrl+V sintético**; verifique se a janela de destino
   está em foco ao injetar.
3. O conteúdo é marcado como secreto (`x-kde-passwordManagerHint=secret`) e o
   clipboard é restaurado após o paste - isso é por design (LGPD), não um bug.

---

## Build: `glslc não encontrado`

**Sintoma:** aviso de CMake sobre `glslc` ausente.

**Causa:** o compilador de shaders SPIR-V não está instalado.

**O que fazer:** instale `glslc` (`sudo dnf install glslc`). O build **continua sem
ele** (apenas não recompila os shaders Vulkan), mas instalar é recomendado para o
backend GPU.

---

## Build: QtKeychain ausente no sistema

**Sintoma:** mensagem de que o QtKeychain está sendo buildado via FetchContent.

**Causa:** o pacote `qtkeychain-qt6-devel` não está instalado.

**O que fazer:** é seguro - o CMake busca a versão `0.15.0` via FetchContent (tag
fixada, build reproduzível) e linka estaticamente. Para evitar o download, instale
`qtkeychain-qt6-devel` (ver [Instalação](Instalacao)).

---

## Build: erros falsos do clangd após mexer em headers de porta

**Sintoma:** dezenas de erros "no member" / "file not found" no editor após
criar/reescrever um header de porta (interface).

**Causa:** índice do clangd desatualizado (stale), não erro real.

**O que fazer:** force um rebuild (`touch` no arquivo + `cmake --build build`). **O
compilador real é a verdade**, não o diagnóstico do editor.

---

## Testes: falham por efeito colateral de injeção/clipboard

**Sintoma:** testes de injeção de texto digitam `Ctrl+V` real na janela ativa ou
poluem o clipboard.

**Causa:** em uma sessão KDE de desenvolvimento, o `FakeInput` está **vivo** no
session bus.

**O que fazer:** rode a suíte em modo headless com `QT_QPA_PLATFORM=offscreen` (ver
[Contribuindo](Contribuindo)). Os testes detectam o backend vivo e usam `QSKIP` quando
apropriado.

---

[← Voltar ao Home](Home) · Próximo: [Contribuindo](Contribuindo)

---

*Revisão: 2026-06-04 · Owner: technical-writer · Deriva de `docs/adr/0002`, `CMakeLists.txt`, `ci.yml` e aprendizados técnicos (CLAUDE.md).*
