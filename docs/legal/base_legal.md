# Base Legal por Operação de Tratamento (LGPD)

> **AVISO JURÍDICO.** Este documento é orientação técnica do CLO interno para alinhamento com advogado humano. NÃO constitui aconselhamento jurídico vinculante. As bases legais aqui propostas precisam de validação por profissional habilitado antes de qualquer uso em produção com dado real de paciente.

- **Lei aplicável:** Lei 13.709/2018 (LGPD).
- **Natureza dos dados:** o app trata, em larga medida, **dados pessoais sensíveis** (dados referentes à saúde e dados biométricos), regidos pelo **art. 11** da LGPD, e não apenas pelo art. 7.
- **Arquitetura:** app desktop, 100% offline, sem compartilhamento com terceiros. Dados em SQLite cifrado (AES-256-GCM) no computador do médico.
- **Papéis (a confirmar com advogado):** o médico/clínica é o **controlador** dos dados dos pacientes. O fornecedor do software, por não acessar dado algum (zero-cloud), tende a NÃO ser operador no sentido do art. 5 VII, mas isso depende do modelo de distribuição e de suporte (ver "Aspectos para advogado").

---

## Por que art. 11 e não só art. 7

O art. 7 lista as bases legais para dados pessoais "comuns". Dado de saúde e dado biométrico são **dados sensíveis** (art. 5 II), cujo tratamento só é permitido nas hipóteses do **art. 11**. Como praticamente toda operação do app envolve saúde e/ou biometria, a base legal central é o art. 11, tipicamente:

- **art. 11, II, "a"** — consentimento específico e destacado do titular; ou
- **art. 11, II, "f"** — tutela da saúde, em procedimento realizado por profissionais de saúde, serviços de saúde ou autoridade sanitária.

A hipótese "f" (tutela da saúde) costuma ser a mais adequada para o ato clínico em si (o médico documentando a consulta), **dispensando consentimento** para essa finalidade. O consentimento (art. 11 II a) ganha relevância para finalidades acessórias, em especial a **biometria de voz** e usos que excedam a documentação clínica estrita.

---

## Mapeamento operação → base legal

| # | Operação | Categoria do dado | Base legal proposta | Observações | Validação jurídica |
|---|----------|-------------------|---------------------|-------------|--------------------|
| 1 | Gravação de voz do **médico** (para transcrição) | Voz do próprio controlador/operador | Não é dado de paciente. Tratamento de dado do próprio profissional, no exercício de sua atividade. Se houver biometria derivada, ver op. 4. | A voz do médico, isoladamente, não é dado de paciente. O ponto sensível é o **embedding biométrico** (op. 4), não a captura bruta para transcrever. | Média |
| 2 | Gravação de voz do **paciente** (para transcrição) | Dado sensível: saúde (conteúdo da consulta) + voz | **art. 11, II, "f"** (tutela da saúde por profissional de saúde) como base primária para o ato clínico. **art. 11, II, "a"** (consentimento) recomendável como reforço e para finalidades acessórias. | A voz do paciente carrega conteúdo clínico (sintomas, diagnóstico). A finalidade "documentar a consulta" enquadra-se na tutela da saúde. Informar o paciente de que está sendo gravado é dever de transparência (art. 9) independentemente da base. | **Alta** |
| 3 | Transcrição em texto (segmentos com falante) | Dado sensível: saúde | **art. 11, II, "f"** (tutela da saúde) — é o prontuário/registro clínico em forma textual. | A transcrição é a materialização do registro clínico. Princípio da finalidade (art. 6 I) e minimização (art. 6 III): usar só para a documentação clínica. | **Alta** |
| 4 | **Embedding biométrico** de voz do médico (DoctorLock) | Dado sensível: **biometria** (art. 5 II / art. 11) | **art. 11, II, "a"** (consentimento específico) do médico, OU legítimo enquadramento como medida de segurança/autenticação do próprio operador. NÃO usar tutela da saúde aqui (finalidade é diarização/identificação, não cuidado). | Biometria é dado sensível mesmo sendo do médico. O embedding serve para distinguir médico de paciente (diarização). Recomenda-se: (a) consentimento informado do médico; (b) deixar claro que o embedding NÃO é usado para identificar pacientes biometricamente. **Se no futuro houver embedding de paciente, isso é tratamento biométrico de sensível e exige base própria + consentimento.** | **Alta** |
| 5 | Armazenamento em SQLite local cifrado | Saúde + biometria + voz (todos os acima em repouso) | Mesma base da operação que originou o dado (op. 2, 3, 4). Armazenamento é continuidade do tratamento, não nova base. | Segurança (art. 6 VII, art. 46): AES-256-GCM, chave no keystore do SO, OPENSSL_cleanse, anonimização em logs. A criptografia é **medida de segurança**, não base legal. Retenção e expurgo: ver `politica_retencao.md`. | Média |
| 6 | Exportação de transcrição (.txt/.md/.json) | Saúde (texto clínico em claro) | Mesma base do registro (op. 3). A exportação é uso pelo próprio controlador. | **Ponto de risco máximo:** arquivos exportados saem do cofre cifrado e ficam em claro no disco. O controlador assume a guarda. Recomenda-se alerta na UI no momento da exportação e orientação de armazenamento seguro. Se a exportação destinar dado a terceiro, surge **compartilhamento** e nova análise de base + eventual DPA. | **Alta** |

---

## Princípios LGPD transversais (art. 6) aplicáveis a todas as operações

- **Finalidade (I):** documentação e apoio à consulta clínica. Não usar para treino de modelo, marketing ou perfilamento.
- **Adequação / Necessidade / Minimização (II, III):** capturar e reter apenas o necessário para a transcrição clínica.
- **Transparência (VI) e Livre acesso (IV):** o paciente deve poder saber que é gravado e solicitar acesso/eliminação.
- **Segurança e Prevenção (VII, VIII):** criptografia em repouso, chave no keystore, expurgo seguro.
- **Não discriminação (IX).**
- **Responsabilização e prestação de contas (X):** este documento, a ROPA e a política de retenção são parte da evidência de accountability.

---

## Direitos do titular (art. 18) — implicações técnicas

| Direito | Implicação no app |
|---------|-------------------|
| Confirmação e acesso (I, II) | Médico consegue localizar e exibir a sessão do paciente. |
| Correção (III) | Edição da transcrição. |
| Anonimização / eliminação (IV, VI) | Expurgo seguro (secure_delete + VACUUM, já implementado nos IDs 152). Exportações em claro também precisam ser eliminadas. |
| Portabilidade (V) | Exportação .json cobre parcialmente. |
| Informação sobre compartilhamento (VII) | NENHUM compartilhamento automático (zero-cloud). |

---

## Aspectos que exigem advogado real (não decidir sozinho)

1. **Escolha definitiva entre tutela da saúde (art. 11 II f) e consentimento (art. 11 II a)** para a voz/transcrição do paciente, e se há necessidade de ambos.
2. **Papel do fornecedor do software:** controlador, operador ou nenhum dos dois (modelo zero-cloud). Define necessidade de DPA.
3. **Dever de informar o paciente sobre a gravação** e a forma (verbal, termo escrito, aviso na recepção).
4. **Tratamento de menores e incapazes** (art. 14): consentimento de responsável.
5. **Conselhos de classe (CFM/CRM):** prontuário eletrônico, guarda de áudio de consulta, sigilo médico (resoluções do CFM podem impor regras adicionais às da LGPD).
6. **Biometria de voz como dado sensível:** validar consentimento e base para o DoctorLock.
7. **Exportação e eventual repasse a terceiros** (operadora de saúde, outro médico): base legal e DPA.
8. **Prazo de guarda do prontuário** (regra do CFM, frequentemente 20 anos) vs. minimização da LGPD: ver `politica_retencao.md`.

---

## Referências

- LGPD, Lei 13.709/2018, arts. 5, 6, 7, 9, 11, 14, 18, 46.
- `docs/legal/ropa.md` — registro das atividades de tratamento.
- `docs/legal/politica_retencao.md` — retenção e expurgo (a criar, se ainda não existir).
- CLAUDE.md do projeto — medidas técnicas (AES-256-GCM, keychain, anonimização em logs).
