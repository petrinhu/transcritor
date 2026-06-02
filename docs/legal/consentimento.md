# Aviso de Gravação e Captura de Consentimento do Paciente

> **AVISO JURÍDICO.** Documento de orientação técnica do CLO interno (Cláudio) para alinhamento com advogado humano. NÃO constitui aconselhamento jurídico vinculante. Os textos de aviso e os modelos de termo abaixo são minutas de referência e DEVEM ser revisados por profissional habilitado antes de uso real com pacientes. Campos entre colchetes `[...]` são placeholders.

Este documento cobre o **dever de transparência** (LGPD art. 9) — informar o paciente de que a consulta será gravada/transcrita — e o **registro do consentimento** quando aplicável. Ele NÃO decide sozinho a base legal: ver `base_legal.md`.

---

## 1. Base legal: consentimento (art. 11 II "a") vs. tutela da saúde (art. 11 II "f")

| Hipótese | Quando se aplica | Consentimento exigido? |
|----------|------------------|------------------------|
| **art. 11, II, "f"** — tutela da saúde por profissional/serviço de saúde | Documentação clínica da consulta (o ato de registrar o atendimento) | **Não** é a base. Mas o dever de **informar** (art. 9, transparência) permanece. |
| **art. 11, II, "a"** — consentimento específico e destacado | Finalidades acessórias (ex.: biometria de voz para diarização) e como reforço de transparência | **Sim**, livre, informado, inequívoco, específico e destacado. |

**Orientação técnica (a validar com advogado):** o conteúdo clínico tende a apoiar-se na **tutela da saúde** (não depende de consentimento), mas o paciente **deve ser informado** da gravação. O **consentimento** é recomendado como reforço e é a base para usos acessórios. Quando em dúvida, o controlador pode optar por colher consentimento — porém consentimento mal colhido (não livre, p.ex. condicionando o atendimento) é inválido e não deve ser a única base do ato clínico.

---

## 2. Texto de aviso verbal (a ser lido pelo médico antes de gravar)

> Minuta — adaptar ao caso concreto. Versão do aviso: **v1**.

"Senhor(a) `[nome do paciente]`, informo que esta consulta será **gravada e transcrita automaticamente** por um programa que funciona **apenas neste computador**, sem envio para a internet ou para terceiros. O objetivo é **documentar o seu atendimento** no prontuário. As informações ficam **protegidas por criptografia** e o(a) senhor(a) pode, a qualquer momento, solicitar **acesso, correção ou eliminação** desses dados. O(a) senhor(a) está de acordo com a gravação?"

- O aviso deve ser dado **antes do início da captura**.
- A resposta do paciente deve ser registrada no app (ver §4).

---

## 3. Termo de consentimento escrito (modelo opcional)

> Use quando a clínica adotar consentimento documentado (recomendado para finalidades acessórias, menores/incapazes, ou por política interna). Minuta — revisar com advogado.

---
**TERMO DE CIÊNCIA E CONSENTIMENTO PARA GRAVAÇÃO E TRANSCRIÇÃO DE CONSULTA**

Eu, `[nome completo do paciente]`, documento `[CPF/RG]`, declaro que fui informado(a) por Dr(a). `[nome do médico]` (CRM `[nº]`) de que a minha consulta será **gravada em áudio e transcrita automaticamente**, com as seguintes condições:

1. **Finalidade:** documentação clínica do meu atendimento (prontuário) e apoio à consulta.
2. **Processamento local:** os dados são tratados **exclusivamente neste computador**, de forma **offline**, sem envio à internet, nuvem ou terceiros.
3. **Segurança:** os dados são armazenados de forma **criptografada**.
4. **Meus direitos (LGPD art. 18):** posso solicitar confirmação, acesso, correção, anonimização ou eliminação dos meus dados, e revogar este consentimento a qualquer tempo, sem prejuízo do atendimento.
5. **Retenção:** os dados serão guardados conforme a política de retenção aplicável (incluindo prazos do prontuário médico). Ver `politica_retencao.md`.
6. **Encarregado (DPO):** `[nome / e-mail de contato]`.

`[ ]` **Consinto** com a gravação e transcrição da consulta.
`[ ]` **Não consinto** (atendimento prossegue sem gravação).

Local e data: `[___]`     Assinatura do paciente/responsável: `[___]`

Versão do termo: **v1**
---

---

## 4. Como registrar o consentimento no app

Requisitos mínimos para que o registro tenha valor probatório (accountability, art. 6 X):

| Campo a registrar | Descrição | Onde |
|-------------------|-----------|------|
| Confirmação | Booleano: paciente foi avisado / consentiu / recusou | Metadado da sessão (SQLite cifrado) |
| Timestamp | Data/hora da confirmação (UTC + local) | Metadado da sessão |
| Versão do aviso/termo | Ex.: aviso `v1`, termo `v1` (vincula ao texto exato exibido) | Metadado da sessão |
| Modalidade | verbal / escrito (com anexo digitalizado opcional) | Metadado da sessão |
| Identificação do registrante | médico/operador que colheu | Metadado da sessão |

**Diretrizes técnicas (a implementar — não decidir design sozinho, abrir AskUserQuestion ao usuário):**

- A confirmação é **dado da sessão** e deve ser gravada **dentro do cofre cifrado** (mesma proteção AES-256-GCM das demais informações da sessão).
- **Versionar o texto do aviso/termo:** guardar a versão (`v1`, `v2`, ...) junto com a confirmação, para provar QUE texto o paciente viu. Mudou o texto → nova versão.
- **Sem gravação sem confirmação registrada** (recomendado): bloquear o início da captura até a confirmação ser marcada, ou registrar explicitamente "recusou" / "tutela da saúde sem consentimento" conforme a base adotada.
- LGPD em texto claro: a confirmação é metadado, não conteúdo clínico, mas como liga o paciente a uma consulta, trate com o mesmo cuidado de PII (ver memória `feedback_lgpd_pii.md`).

> Esta funcionalidade ainda **não existe** no código. Sugere-se item de TODO próprio (campo de confirmação + timestamp + versão na tabela de sessões). Implementação por agent de engenharia, não inline.

---

## 5. Casos especiais

| Caso | Tratamento | Base / referência |
|------|------------|-------------------|
| **Menor de idade** | Consentimento por **pelo menos um dos pais ou responsável legal** (art. 14). Para crianças, melhor interesse e informação em linguagem acessível. Registrar identificação do responsável. | LGPD art. 14 |
| **Incapaz / sem discernimento** | Consentimento/representação pelo responsável legal/curador. | LGPD art. 11; legislação civil |
| **Urgência / emergência** | A tutela da saúde (art. 11 II "f") e a proteção da vida/incolumidade física (art. 11 II "e") podem amparar o tratamento sem consentimento prévio; informar assim que possível. | LGPD art. 11 II "e"/"f" |
| **Recusa do paciente** | Respeitar: prosseguir a consulta **sem gravação**. Registrar a recusa. A recusa de gravação não pode condicionar o atendimento. | art. 9 (transparência), validade do consentimento |
| **Revogação posterior** | Permitir eliminação dos dados gravados (art. 18 VI), respeitada eventual obrigação legal de guarda do prontuário (ver `politica_retencao.md`). | art. 8 §5, art. 18 |

---

## 6. Pendências jurídicas (exigem advogado real)

1. Definir, por escrito, **se o consentimento é exigido** ou se o tratamento se ampara apenas na tutela da saúde — e em que finalidades cada base se aplica.
2. Validar os **textos de aviso e termo** (linguagem, completude, conformidade com CFM/sigilo médico).
3. Confirmar regra de **menores/incapazes** e documentação do responsável.
4. Definir se o **registro digital da confirmação** é suficiente ou se exige assinatura física/eletrônica qualificada.
5. Tratamento de **revogação** vs. dever de guarda do prontuário (conflito a reconciliar em `politica_retencao.md`).

---

## 7. Histórico de revisão

| Data | Versão | Autor | Mudança |
|------|--------|-------|---------|
| 2026-06-02 | 0.1 (rascunho) | CLO interno (Cláudio) | Criação do modelo de aviso/consentimento. Aviso verbal v1, termo escrito v1. Pendente validação por advogado. |
