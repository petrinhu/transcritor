# Configuração

> **Tipo:** How-to · **Público:** desenvolvedores e usuários técnicos

Esta página descreve a configuração inicial do aplicativo (SetupWizard), a seleção do
engine de transcrição, o cadastro do nome do médico e as principais chaves de
preferência (`QSettings`) usadas pelo Transcritor Médico.

[← Voltar ao Home](Home)

---

## Primeiro uso: o SetupWizard (obrigatório)

No primeiro uso, o aplicativo abre o **Assistente de Configuração** (`SetupWizard`).
Ele é **obrigatório** (decisão de projeto, ID-281): enquanto o setup nunca foi
concluído, **não é possível cancelar, fechar a janela (X) ou sair com Esc**. O wizard
só libera o aplicativo depois que você o completa.

A obrigatoriedade é controlada pela chave `geral/setup_concluido`:

- ausente/`false` (default) → setup nunca concluído → wizard **obrigatório**;
- `true` → gravado ao finalizar o wizard; nas próximas execuções, cancelar é liberado.

### Páginas do wizard

| Ordem | Página | O que faz |
|---|---|---|
| 0 | **Boas-vindas** | Introdução; checkbox "mostrar ao iniciar" (grava `geral/exibir_wizard_ao_iniciar`). No primeiro uso, exibe o aviso de obrigatoriedade. |
| 1 | **Áudio** | Seleção do dispositivo de microfone, com teste de áudio ao vivo. |
| 2 | **Modelo (STT)** | Seleção do **engine STT** e do **modelo** a baixar; mostra requisito de VRAM por engine. |
| 3 | **ECAPA-TDNN** | Download do modelo de diarização (voz do médico × paciente). |
| 4 | **Conclusão** | Finaliza e grava as preferências. |

As preferências são gravadas **somente ao aceitar (Finish)**, nunca ao cancelar.

---

## Seleção do engine STT

A página de Modelo lista os engines do catálogo
[`config/engines.json`](../src/branch/main/config/engines.json) e popula os modelos
disponíveis para cada um. Engines marcados como não instalados (compilados em modo
*stub*) aparecem, mas só funcionam se você os habilitou no build (ver
[Instalação](Instalacao) e a referência completa em [Motores STT](Motores-STT)).

A escolha do engine é persistida em `ai/engine` (default `whisper`) e o modelo padrão
em `ai/modelo_padrao`.

---

## Nome do médico (DoctorLock)

O nome do médico é usado na diarização e na rotulagem dos segmentos. Ele pode ser
configurado no app e é lido **em tempo de execução** (trocar o nome não exige
reiniciar o motor).

- Chave em claro (fallback): `doctor/nome_medico`.
- Chave cifrada (preferencial, ID-148): `doctor/nome_medico_enc`.

> O **embedding biométrico** da voz do médico (que distingue médico de paciente) é
> dado sensível sob a LGPD e tem regras próprias de retenção e revogação - ver
> [Segurança e LGPD](Seguranca-e-LGPD).

---

## Modelos baixados pelo Wizard

Os modelos (Whisper, ECAPA-TDNN, etc.) são **baixados pelo próprio Wizard** a partir
das URLs do catálogo `engines.json`, com verificação de **SHA-256** quando o catálogo
informa o hash. Nada é embarcado no binário nem buscado de serviços de nuvem do
projeto - o app é 100% offline; só o download inicial dos modelos usa a rede.

Detalhes de cada engine, URLs e tamanhos: [Motores STT](Motores-STT).

---

## Chaves de preferência (`QSettings`) principais

As chaves são centralizadas em
[`include/utils/settings_keys.hpp`](../src/branch/main/include/utils/settings_keys.hpp)
(namespace `SK`) - fonte única da verdade. As mais relevantes para administração:

| Chave | Default | Significado |
|---|---|---|
| `geral/setup_concluido` | `false` | Marca se o SetupWizard já foi concluído (controla a obrigatoriedade). |
| `geral/exibir_wizard_ao_iniciar` | `true` | Reabrir o wizard a cada início. |
| `ai/engine` | `whisper` | Engine STT selecionado. |
| `ai/modelo_padrao` | `base` | Modelo STT padrão. |
| `ai/modelo_ecapa` | - | Modelo de diarização (ECAPA-TDNN). |
| `ai/especialidade` | `geral` | Especialidade médica para o prompt contextual do STT (ID-42). Valores: geral, cardiologia, neurologia, psiquiatria, ortopedia, pediatria, cirurgia, ginecologia, dermatologia, oftalmologia. |
| `diarizacao/motor` | `ecapa` | `pyannote` (orquestrador pyannote+ECAPA) ou `ecapa` (legado, só ECAPA). |
| `audio/dispositivo_padrao` | - | Microfone selecionado. |
| `doctor/nome_medico` | - | Nome do médico (fallback em claro). |
| `doctor/nome_medico_enc` | - | Nome do médico cifrado (preferencial). |

### Chaves de privacidade / LGPD

| Chave | Default | Significado |
|---|---|---|
| `lgpd/retencao_dias` | `0` | `0` = sem expurgo automático; `N>0` = apaga sessões com mais de N dias (wipe criptográfico real). Ver política de retenção. |
| `lgpd/embedding_retencao_dias` | `0` | `0` = sem expiração do template biométrico; `N>0` = expira após N dias. |
| `lgpd/embedding_data_criacao` | - | Timestamp ISO-8601 de criação do template (relógio da retenção). |
| `lgpd/export_aviso` | - | `nao_mostrar` suprime o aviso ao exportar; qualquer outro valor exibe (fail-secure). |
| `lgpd/clipboard_aviso` | - | Igual ao anterior, para a cópia ao clipboard. |

### Chaves de backup / auto-save

| Chave | Default | Significado |
|---|---|---|
| `autosave/intervalo_ms` | `30000` | Intervalo do auto-save incremental; mínimo efetivo `10000`. |
| `autosave/num_backups` | `3` | Nº de backups cifrados em rotação; clampado a ≥ 1. |

> **Cuidado clínico.** Para `lgpd/retencao_dias`, **não** use valores baixos com dado
> clínico: a guarda de prontuário pode ser exigida por norma do CFM (≈20 anos).
> Manter `0` é o default seguro. Ver
> [`docs/legal/politica_retencao.md`](../src/branch/main/docs/legal/politica_retencao.md).

---

[← Voltar ao Home](Home) · Próximo: [Arquitetura](Arquitetura)

---

*Revisão: 2026-06-04 · Owner: technical-writer · Deriva de `setup_wizard.cpp`, `settings_keys.hpp` e `engines.json`.*
