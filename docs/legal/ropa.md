# ROPA — Registro das Atividades de Tratamento

> **AVISO JURÍDICO.** Documento de orientação técnica do CLO interno para alinhamento com advogado humano. NÃO é aconselhamento jurídico vinculante. Campos entre colchetes `[...]` são **placeholders a preencher** pelo controlador.

ROPA (Records of Processing Activities) é o registro exigido pelo **art. 37 da LGPD**: o controlador e o operador devem manter registro das operações de tratamento que realizam. Este arquivo serve de modelo mínimo para o uso do Transcritor Médico.

---

## 1. Identificação do controlador

| Campo | Valor |
|-------|-------|
| Controlador (nome) | Dr(a). `[NOME COMPLETO DO MÉDICO/CLÍNICA]` |
| CRM / CNPJ | `[CRM nº / CNPJ da clínica]` |
| Endereço | `[endereço do estabelecimento]` |
| Contato | `[email / telefone]` |

## 2. Encarregado pelo Tratamento de Dados (DPO / Art. 41)

| Campo | Valor |
|-------|-------|
| Encarregado (nome) | `[NOME DO ENCARREGADO — placeholder]` |
| E-mail do Encarregado | `[email-do-dpo@dominio]` — *placeholder* |
| Observação | Em consultório individual, o próprio médico pode acumular a função, mas a indicação e o canal de contato devem ser publicados ao titular (art. 41 §1). Validar com advogado. |

## 3. Operador / Suboperadores

| Item | Valor |
|------|-------|
| Operador | NENHUM tratamento por terceiro. O software é 100% offline (zero-cloud). |
| Subprocessadores que tocam PII | NENHUM. Sem APIs externas, sem nuvem, sem telemetria. |
| Necessidade de DPA | A confirmar com advogado conforme o papel do fornecedor do software (ver `base_legal.md`, item 2 dos aspectos jurídicos). |

---

## 4. Atividades de tratamento por categoria de dado

### 4.1 Dados de voz (áudio bruto da consulta)

| Atributo | Conteúdo |
|----------|----------|
| Categoria | Áudio de voz (médico e paciente). Dado pessoal; sensível por carregar conteúdo de saúde. |
| Titulares | Médico (controlador/operador) e pacientes. |
| Finalidade | Insumo para transcrição automática da consulta. |
| Base legal | art. 11 II "f" (tutela da saúde); voz do médico ver `base_legal.md` op. 1. |
| Retenção | Ver `politica_retencao.md`. Recomenda-se não reter o áudio bruto além do necessário para gerar/validar a transcrição. |
| Compartilhamento | NENHUM (processamento e armazenamento locais). |

### 4.2 Dados de saúde (transcrição textual / conteúdo clínico) — art. 9 / art. 11

| Atributo | Conteúdo |
|----------|----------|
| Categoria | Dado sensível de saúde (art. 5 II): segmentos de transcrição, hipóteses, conduta, exame físico. |
| Titulares | Pacientes. |
| Finalidade | Documentação clínica e apoio à consulta. |
| Base legal | art. 11 II "f" (tutela da saúde). Ver `base_legal.md` ops. 2 e 3. |
| Retenção | Prazo de guarda de prontuário (regra do CFM) vs. minimização. Ver `politica_retencao.md`. |
| Compartilhamento | NENHUM automático. Exportação manual é responsabilidade do controlador. |

### 4.3 Dados biométricos (embedding de voz — DoctorLock) — art. 5 II / art. 11

| Atributo | Conteúdo |
|----------|----------|
| Categoria | Dado sensível biométrico: embedding vetorial ECAPA-TDNN da voz do médico. |
| Titulares | Médico. |
| Finalidade | Diarização: distinguir a fala do médico da do paciente. NÃO é usado para identificar pacientes. |
| Base legal | art. 11 II "a" (consentimento específico do médico) e/ou segurança/autenticação do operador. Ver `base_legal.md` op. 4. |
| Retenção | Enquanto o perfil DoctorLock estiver ativo; eliminável a pedido. |
| Compartilhamento | NENHUM. |

### 4.4 Dados armazenados em repouso (SQLite cifrado)

| Atributo | Conteúdo |
|----------|----------|
| Categoria | Agregação das categorias acima, em repouso. |
| Local | Banco SQLite no computador do controlador. |
| Base legal | A mesma da operação de origem (armazenamento não cria base nova). |
| Retenção | Ver `politica_retencao.md`. |
| Compartilhamento | NENHUM. |

---

## 5. Finalidades (consolidado)

- Transcrição automática de consultas médicas.
- Documentação e registro clínico (prontuário).
- Apoio à produtividade do médico (comandos de voz, formatação de seções).
- Diarização (separação médico/paciente) via biometria de voz do médico.

## 6. Base legal (consolidado)

Detalhamento por operação em **`docs/legal/base_legal.md`**. Síntese:
- Conteúdo clínico (voz e texto do paciente): **art. 11 II "f"** (tutela da saúde).
- Biometria de voz do médico: **art. 11 II "a"** (consentimento) e/ou segurança do operador.

## 7. Retenção e eliminação

Detalhamento em **`docs/legal/politica_retencao.md`** (a manter atualizado). Mecanismos técnicos já implementados: expurgo seguro com `PRAGMA secure_delete=ON` + `VACUUM`, FK `ON DELETE CASCADE`, `OPENSSL_cleanse` em material sensível.

## 8. Compartilhamento e transferência internacional

- Compartilhamento com terceiros: **NENHUM**. Dados não saem do computador do médico.
- Transferência internacional (art. 33): **NÃO se aplica** (zero-cloud, sem provedor externo).

## 9. Medidas técnicas e organizacionais de segurança (art. 46)

| Medida | Status |
|--------|--------|
| Criptografia em repouso | AES-256-GCM no SQLite. |
| Gestão de chave | Chave-mestra no keystore do SO (Secret Service/KWallet via QtKeychain); não em plaintext-at-rest. |
| Derivação de chave | Argon2id (senha) + HKDF (expansão); RAND_bytes para DEKs. |
| Expurgo seguro | `secure_delete=ON` + `VACUUM` + FK CASCADE. |
| Limpeza de memória | `OPENSSL_cleanse` em buffers sensíveis. |
| Anonimização em logs | AnonimizadorLGPD injetado no Logger; PII anonimizada antes de stderr e arquivo. |
| Clipboard | Hint `x-kde-passwordManagerHint=secret` + restauração temporizada para não vazar PII ao histórico do clipboard. |
| Offline / zero-cloud | Sem APIs externas, sem telemetria. |
| Medidas organizacionais | **A definir pelo controlador** (controle de acesso físico ao computador, backup cifrado, política de senha do SO). Placeholder. |

---

## 10. Histórico de revisão

| Data | Versão | Autor | Mudança |
|------|--------|-------|---------|
| 2026-06-02 | 0.1 (rascunho) | CLO interno (Cláudio) | Criação do ROPA inicial. Pendente revisão por advogado e preenchimento dos placeholders. |
