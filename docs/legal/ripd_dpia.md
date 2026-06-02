# RIPD / DPIA — Relatório de Impacto à Proteção de Dados Pessoais

> **AVISO JURÍDICO.** Documento de orientação técnica do CLO interno (Cláudio) para alinhamento com advogado humano e validação por Encarregado (DPO). NÃO constitui aconselhamento jurídico vinculante. As avaliações de risco e a decisão de prosseguir com o tratamento precisam de validação por profissional habilitado antes de uso em produção com dado real de paciente. Campos entre colchetes `[...]` são placeholders a preencher.

RIPD (Relatório de Impacto à Proteção de Dados Pessoais), equivalente brasileiro do DPIA (Data Protection Impact Assessment), é previsto no **art. 5, XVII** e **art. 38** da LGPD. A ANPD pode determiná-lo; e ele é fortemente recomendado sempre que houver tratamento de **dados sensíveis em larga escala ou de alto risco**. Como o Transcritor Médico trata **dados de saúde e biométricos**, este RIPD é tratado como obrigatório de fato.

- **Lei aplicável:** Lei 13.709/2018 (LGPD), arts. 5 XVII, 6, 11, 38, 46, 50.
- **Documentos correlatos:** `base_legal.md` (base por operação), `ropa.md` (registro de atividades), `politica_retencao.md` (retenção/expurgo), `consentimento.md` (aviso e consentimento).

---

## 1. Identificação e contexto

| Campo | Valor |
|-------|-------|
| Sistema avaliado | Transcritor Médico (voice-medical-transcriber) — app desktop |
| Versão / release | `[versão avaliada — ex.: 1.0]` |
| Controlador | Dr(a). `[NOME / CLÍNICA]` (ver ROPA §1) |
| Encarregado (DPO) | `[NOME / e-mail]` (ver ROPA §2) |
| Operador / suboperadores | NENHUM. App 100% offline, zero-cloud, sem telemetria. |
| Data da avaliação | 2026-06-02 (rascunho v0.1) |
| Responsável pela avaliação | CLO interno (Cláudio) — pendente validação por advogado/DPO |

---

## 2. Finalidade do tratamento

- **Finalidade primária:** transcrição automática e documentação clínica da consulta médica (prontuário em forma textual).
- **Finalidades acessórias:** diarização (separar fala do médico da do paciente) via biometria de voz do médico; apoio à produtividade (comandos de voz, formatação de seções).
- **Finalidades expressamente EXCLUÍDAS:** treino de modelo de IA com dado do paciente, marketing, perfilamento, compartilhamento ou venda de dados. O processamento é 100% local.
- **Princípio da finalidade (art. 6 I):** o tratamento limita-se à documentação e ao apoio ao ato clínico; qualquer uso novo exige nova base legal e reavaliação deste RIPD.

---

## 3. Categorias de dados e titulares

| Categoria | Sensível? | Titular | Origem | Referência |
|-----------|-----------|---------|--------|------------|
| Áudio de voz do paciente | Sim (saúde + voz) | Paciente | Captura por microfone | ROPA §4.1 |
| Transcrição textual (conteúdo clínico) | Sim (saúde, art. 5 II) | Paciente | Derivada do áudio | ROPA §4.2 |
| Embedding biométrico de voz (DoctorLock) | Sim (biometria, art. 5 II) | Médico | ECAPA-TDNN sobre voz do médico | ROPA §4.3 |
| Áudio/voz do médico | Dado pessoal do profissional | Médico | Captura por microfone | base_legal.md op. 1 |
| Metadados de sessão (nome do médico cifrado, timestamps) | Identificação | Médico/paciente | Gerados pelo app | ROPA §4.4 |
| Logs operacionais | PII anonimizada antes de gravar | — | AnonimizadorLGPD | CLAUDE.md ID-149/151 |

**Volume:** o tratamento é em escala individual de consultório (um médico por instalação), mas envolve **dado sensível** — o que por si eleva o nível de atenção, independentemente do volume.

---

## 4. Necessidade e proporcionalidade (art. 6 II, III)

| Princípio | Avaliação |
|-----------|-----------|
| Adequação | O tratamento (transcrever a consulta) é compatível com a finalidade informada (documentação clínica). |
| Necessidade / minimização | Captura-se apenas o necessário para gerar a transcrição. **Recomendação:** não reter áudio bruto além do necessário para validar o texto (ver `politica_retencao.md`). |
| Proporcionalidade da biometria | O embedding de voz do médico é o meio menos invasivo para diarização confiável offline; NÃO há biometria de paciente. A medida é proporcional à finalidade (separar falantes). |
| Alternativas menos invasivas consideradas | Transcrição sem diarização (rejeitada: perde a separação médico/paciente, essencial ao prontuário); diarização sem biometria (menos confiável). Decisão documentada para accountability. |

---

## 5. Riscos identificados

Escala adotada: Probabilidade (Baixa/Média/Alta) × Impacto (Baixo/Médio/Alto) → Risco residual após mitigação.

### 5.1 Riscos técnicos

| # | Risco | Prob. | Impacto | Risco residual | Mitigação |
|---|-------|-------|---------|----------------|-----------|
| T1 | Vazamento do banco em repouso (cópia do arquivo SQLite) | Média | Alto | **Baixo** | AES-256-GCM; chave-mestra no keystore do SO (não plaintext-at-rest); descorrelação chave↔dado (ID-169) |
| T2 | Chave-mestra exposta em plaintext | Baixa | Alto | **Baixo** | QtKeychain (Secret Service/KWallet); migração KEK-invariante (ID-169) |
| T3 | KDF fraco / chave previsível | Baixa | Alto | **Baixo** | Argon2id (senha) + HKDF (expansão) + RAND_bytes (DEKs) com checagem de retorno (ID-236) |
| T4 | PII em logs / journald | Média | Médio | **Baixo** | AnonimizadorLGPD injetado no Logger antes de stderr e arquivo (ID-149/151) |
| T5 | PII no histórico do clipboard ao injetar texto | Média | Médio | **Baixo** | Hint `x-kde-passwordManagerHint=secret` + restauração temporizada (ID-40) |
| T6 | Resíduo decifrável após exclusão | Média | Médio | **Baixo** | `PRAGMA secure_delete=ON` + `VACUUM` + FK `ON DELETE CASCADE` (ID-152) |
| T7 | Exportação em claro (.txt/.md/.json) fora do cofre | **Alta** | Alto | **Médio/Alto** | **Risco aberto.** Arquivos exportados saem cifrados. Mitigação parcial: alerta na UI; orientação ao controlador. Medida organizacional pendente. |
| T8 | Sincronização do repo/dados para nuvem (`~/IDrive`) | Média | Alto | **Baixo** | Cofre cifrado + chave fora do diretório sincronizado (keystore do SO). Validar que exportações em claro NÃO caiam em pasta sincronizada (liga a T7). |
| T9 | Acesso indevido à máquina destravada | Média | Alto | **Médio** | Fora do escopo do app (medida organizacional do controlador): senha do SO, bloqueio de tela. |

### 5.2 Riscos organizacionais / a pacientes

| # | Risco | Prob. | Impacto | Risco residual | Mitigação |
|---|-------|-------|---------|----------------|-----------|
| O1 | Paciente não informado da gravação (falta de transparência, art. 9) | Média | Alto | **Médio** | Aviso verbal/escrito + registro de confirmação (ver `consentimento.md`). Medida organizacional dependente do médico. |
| O2 | Tratamento de menor/incapaz sem consentimento de responsável (art. 14) | Média | Alto | **Médio** | Procedimento específico em `consentimento.md`; validação jurídica. |
| O3 | Retenção além do necessário / conflito CFM × LGPD | Média | Médio | **Baixo/Médio** | `politica_retencao.md` + `expurgarSessoesAntigas()` (ID-47) configurável por `SK::kRetencaoDias`. |
| O4 | Ausência de DPO/canal de contato publicado ao titular (art. 41) | Média | Médio | **Médio** | Placeholder na ROPA §2; preencher e publicar. |
| O5 | Incidente sem rota de notificação à ANPD | Baixa | Alto | **Médio** | Definir plano de resposta a incidente + notificação à ANPD (prazo razoável; alinhar com Narciso/CISO). |

---

## 6. Medidas de mitigação

### 6.1 Técnicas já implementadas (evidência no CLAUDE.md / código)

- Criptografia em repouso AES-256-GCM no SQLite.
- Chave-mestra no keystore do SO via QtKeychain; sem plaintext-at-rest (ID-169).
- Argon2id + HKDF + RAND_bytes com checagem (ID-90, ID-236).
- Expurgo seguro: `secure_delete=ON` + `VACUUM` + FK CASCADE (ID-152); `expurgarSessoesAntigas()` (ID-47).
- `OPENSSL_cleanse` em buffers sensíveis.
- Anonimização de PII em logs antes de qualquer saída (ID-149/151).
- Proteção de clipboard contra vazamento de PII (ID-40).
- Arquitetura 100% offline, zero-cloud, sem telemetria.

### 6.2 Organizacionais a implementar (responsabilidade do controlador)

- Publicar Encarregado (DPO) e canal de contato ao titular (art. 41) — preencher ROPA §2.
- Procedimento de aviso/consentimento de gravação (ver `consentimento.md`) e registro da confirmação.
- Política de retenção parametrizada e revisada (ver `politica_retencao.md`).
- Alerta de UI no momento da exportação em claro + orientação de guarda segura (mitiga T7).
- Garantir que exportações em claro não residam em pasta sincronizada para nuvem (T8).
- Plano de resposta a incidente com rota de notificação à ANPD e ao titular (O5) — alinhar com Narciso/CISO.
- Controle de acesso físico/lógico à estação de trabalho (T9).

---

## 7. Avaliação e decisão

- **O tratamento é de alto risco?** SIM por natureza (dado sensível de saúde + biometria). A maioria dos **riscos técnicos** foi reduzida a residual **Baixo** pelas medidas implementadas. Os riscos **abertos relevantes** são predominantemente **organizacionais** (T7 exportação em claro, O1 transparência, O4 DPO, O5 incidente) e dependem de ação do controlador.
- **O tratamento pode prosseguir?** `[A DECIDIR pelo controlador + DPO/advogado]`. Recomendação técnica do CLO: prosseguir **condicionado** à implementação das medidas organizacionais da §6.2, em especial o aviso de gravação (`consentimento.md`), a publicação do DPO e o alerta de exportação. Sem isso, T7/O1/O4 mantêm o risco residual em patamar não aceitável.
- **Consulta prévia à ANPD (art. 38 §1):** avaliar com advogado se o nível de risco residual exige consulta prévia. Recomendação preliminar: **não necessária** se as medidas da §6.2 forem implementadas, dado o caráter local e individual do tratamento.

---

## 8. Validação (placeholders)

| Papel | Nome | Parecer | Data | Assinatura |
|-------|------|---------|------|------------|
| Encarregado (DPO) | `[NOME]` | `[aprovado / ressalvas]` | `[data]` | `[ ]` |
| Advogado responsável | `[NOME / OAB]` | `[parecer]` | `[data]` | `[ ]` |
| Controlador (médico/clínica) | `[NOME]` | `[ciência e decisão]` | `[data]` | `[ ]` |

---

## 9. Histórico de revisão

| Data | Versão | Autor | Mudança |
|------|--------|-------|---------|
| 2026-06-02 | 0.1 (rascunho) | CLO interno (Cláudio) | Criação do RIPD/DPIA inicial. Pendente validação por DPO/advogado e preenchimento dos placeholders. |
