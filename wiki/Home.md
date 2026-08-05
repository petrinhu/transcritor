# Transcritor Médico - Wiki técnica

> Transcrição clínica por voz, **100% offline**, cifrada (AES-256-GCM) e nativa de
> Wayland/KDE. Wiki de referência para **desenvolvedores e usuários técnicos**
> (administradores e integradores).

Esta wiki é a porta de entrada técnica do projeto **voice-medical-transcriber**.
Ela **resume e aponta** para a documentação canônica em
[`docs/`](../src/branch/main/docs) - a fonte da verdade. Quando precisar do detalhe
completo (regras, contratos, especificações jurídicas), siga os links para `docs/`.

> **Público.** Esta wiki é técnica. O guia para iniciantes em computação (passo a
> passo, sem assumir conhecimento) é mantido em separado e **não** vive aqui.

---

## O que é

O Transcritor Médico é um aplicativo **desktop** que grava consultas clínicas, gera
uma **transcrição diarizada com timestamps** e exporta o resultado para que o médico
cole numa LLM externa (ChatGPT, Claude, etc.) e obtenha o prontuário SOAP pronto,
para qualquer especialidade médica. Nenhum áudio ou texto sai da máquina.

Fluxo: gravar consulta → transcrição ao vivo (linha provisória) → diarização em lote
pós-stop → exportar SRT + TXT diarizado → LLM externa → prontuário SOAP. A LLM
**não faz parte do app** -- esse passo é externo e manual.

- **Plataforma-alvo:** Fedora 43 + KDE Plasma 6 (Wayland).
- **Linguagem:** C++23 (Qt6 Widgets).
- **STT:** sherpa-onnx v1.13.3 + Whisper large-v3 ONNX, GPU/CUDA. Chunking
  VAD-driven (~10s), decode intermediário ao vivo.
- **Diarização:** sherpa-onnx OfflineSpeakerDiarization (pyannote-segmentation-3.0 +
  CAM++ + FastClustering). C++ puro, zero Python. Rótulos genéricos `pessoa_0,
  pessoa_1, ...` -- sem suposição automática sobre quem é o médico.
- **Export:** SRT (timecode relativo) + TXT (dd/MM/yyyy - HH:mm:ss.zzz | falante: texto).
- **Licença:** GNU Affero General Public License v3.0 (AGPL-3.0).

> **Status do projeto.** Pré-1.0 em desenvolvimento ativo. O gate de release 1.0
> está marcado como **NO-GO** na auditoria consolidada
> [`docs/auditoria/A10_relatorio_final.md`](../src/branch/main/docs/auditoria/A10_relatorio_final.md)
> (pendências de segurança e dívida documental LGPD). Trate esta wiki como referência
> de um produto **em construção**.

---

## Pilares do projeto

| Pilar | O que significa | Onde aprofundar |
|---|---|---|
| **Offline / Zero-cloud** | Sem APIs externas, sem telemetria, sem nuvem. Modelos são baixados pelo Wizard e ficam locais. | [Motores STT](Motores-STT) |
| **Privacidade por padrão** | AES-256-GCM em repouso, chave-mestra no keystore do SO, anonimização de PII em logs. | [Segurança e LGPD](Seguranca-e-LGPD) |
| **Conformidade LGPD (orientação técnica)** | Documentação de base legal, ROPA, retenção e resposta a incidente. **Não substitui aconselhamento jurídico.** | [Segurança e LGPD](Seguranca-e-LGPD) |
| **Wayland-native** | Injeção de texto via DBus (`org.kde.KWin.FakeInput`). Zero X11. | [Arquitetura](Arquitetura) |
| **Clean Architecture + SOLID** | 4 camadas isoladas por portas/adaptadores, `std::expected` para erros. | [Arquitetura](Arquitetura) |

---

## Navegação

| Página | Tipo (Diátaxis) | Para quê |
|---|---|---|
| [Instalação](Instalacao) | How-to | Compilar do código-fonte no Fedora e rodar. |
| [Configuração](Configuracao) | How-to | Primeiro uso (SetupWizard), engine STT, nome do médico, chaves QSettings. |
| [Arquitetura](Arquitetura) | Explicação | Como o sistema é organizado (4 camadas, hexagonal, SOLID). |
| [Segurança e LGPD](Seguranca-e-LGPD) | Explicação | Modelo de criptografia e conformidade com a LGPD. |
| [Motores STT](Motores-STT) | Referência | Engines suportados, `engines.json`, diarização. |
| [Solução de problemas](Solucao-de-Problemas) | How-to | Troubleshooting (keyring, GPU, microfone, Wayland). |
| [Contribuindo](Contribuindo) | How-to | Build/teste, pre-commit, CI, Conventional Commits. |

---

## Fontes da verdade (em `docs/`)

Esta wiki nunca duplica o conteúdo extenso. Os documentos canônicos são:

- [`docs/CONTRACT.md`](../src/branch/main/docs/CONTRACT.md) - regras de código (SOLID, clean code, segurança, Git).
- [`docs/ARCHITECTURE.md`](../src/branch/main/docs/ARCHITECTURE.md) - arquitetura detalhada, threading, pipeline.
- [`docs/TESTES.md`](../src/branch/main/docs/TESTES.md) - procedimentos de teste e auditoria (T01-T17, A01-A10).
- [`docs/ROADMAP.md`](../src/branch/main/docs/ROADMAP.md) - fases e marcos do projeto.
- [`docs/legal/`](../src/branch/main/docs/legal) - base legal, ROPA, RIPD/DPIA, consentimento, retenção, runbook de incidente.
- [`docs/adr/`](../src/branch/main/docs/adr) - Architecture Decision Records.
- [`docs/auditoria/`](../src/branch/main/docs/auditoria) - relatórios de auditoria.

---

## Repositório e contato

- **Repositório:** `github.com/petrinhu/transcritor`
- **Autor:** Dr. Petrus Silva Costa
- **Licença:** [AGPL-3.0](../src/branch/main/LICENSE.md)

---

*Wiki mantida por: technical-writer. Última revisão: 2026-06-18. Versão do produto: pré-1.0 (0.1.0).*
