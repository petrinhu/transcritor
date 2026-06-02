# Direitos do Titular e Runbook de Resposta a Incidente (Breach)

> **AVISO JURÍDICO.** Documento de orientação técnica do CLO interno (Cláudio) para alinhamento com advogado humano e Encarregado (DPO). NÃO constitui aconselhamento jurídico vinculante. Procedimentos, prazos e textos de notificação abaixo são minutas de referência e DEVEM ser validados por profissional habilitado antes de uso real. Campos entre colchetes `[...]` são placeholders a preencher pelo controlador. Onde houver papel "quem faz", o placeholder aponta a pessoa real responsável (médico, DPO, suporte técnico).

Documento em duas partes:
- **PARTE 1 — Direitos do titular (LGPD art. 18):** como o titular exerce cada direito, prazo de resposta, como o app atende tecnicamente e limitações.
- **PARTE 2 — Runbook de resposta a incidente de segurança (breach):** sequência operacional da detecção ao pós-incidente, com prazos, responsáveis e referência técnica no código.

Documentos correlatos: `base_legal.md`, `ropa.md`, `ripd_dpia.md`, `consentimento.md`, `politica_retencao.md`.

---

# PARTE 1 — Direitos do Titular (LGPD art. 18)

## 1.1 Premissas

- **Quem é o titular:** majoritariamente o **paciente** (dado de saúde + voz). O **médico** é titular do próprio embedding biométrico (DoctorLock) e da própria voz.
- **Quem atende o pedido:** o **controlador** (médico/clínica), operacionalmente com apoio do `[DPO / Encarregado — nome, e-mail]` (ver ROPA §2). O fornecedor do software NÃO acessa dado (zero-cloud) e, portanto, não atende pedidos de titular — apenas fornece a ferramenta técnica.
- **Canal de contato do titular:** `[CAMPO A PREENCHER — e-mail/telefone/balcão da clínica para receber requisições do titular]`. Este canal DEVE ser publicado ao paciente (art. 41) — hoje é placeholder na ROPA §2 e risco aberto O4 do RIPD.
- **Prazo geral de resposta (art. 19):** **15 dias** para a confirmação/acesso na forma simplificada; declaração clara e completa em prazo razoável. Eliminação e demais direitos: atender sem demora injustificada, registrando a data.
- **Forma do pedido:** verbal, escrito ou digital. Toda requisição e seu desfecho devem ser registrados (accountability, art. 6 X). Onde a operação tocar o banco, ela é gravada no `audit_log` (ID-34) — `listarAuditLog()` permite à auditoria reconstruir o histórico.

## 1.2 Mapa direito → atendimento técnico

| Direito (art. 18) | Como o titular exerce | Prazo | Como o app atende tecnicamente | Limitações |
|---|---|---|---|---|
| **Confirmação de tratamento (I)** | Pedido ao controlador pelo canal `[...]` | 15 dias (art. 19) | Médico confirma que há/não há sessão do paciente no banco. Consulta às sessões (UI / repositório `IRepositorioSessao`). | Localização depende de o médico identificar a sessão do paciente (não há índice por CPF do paciente hoje; busca por nome/data). |
| **Acesso aos dados (II)** | Idem | 15 dias (art. 19) | Abrir e exibir a transcrição da sessão (descriptografia AES-256-GCM em runtime). Exportar em `.txt/.md/.json` entrega a cópia ao titular. | Exportação gera arquivo **em claro** fora do cofre (risco T7 do RIPD) — orientar guarda/entrega segura e eliminar a cópia depois. |
| **Correção (III)** | Idem | Sem demora; registrar data | Edição da transcrição na UI; alteração persistida cifrada. | Correção de prontuário deve preservar rastreabilidade clínica (não apagar histórico silenciosamente — confirmar regra CFM com advogado). |
| **Anonimização (IV)** | Idem | Sem demora; registrar data | Pode-se anonimizar identificadores via `AnonimizadorLGPD` / mascaramento de PII no texto, mantendo o conteúdo clínico desidentificado. | Anonimização de dado clínico que precisa permanecer identificável no prontuário pode conflitar com a guarda CFM — avaliar caso a caso. |
| **Bloqueio (IV)** | Idem | Sem demora; registrar data | Suspender uso da sessão sem eliminá-la (medida organizacional: não exportar/usar; opcionalmente sinalizar a sessão). | Não há hoje flag técnica de "bloqueado" na sessão — **lacuna**: sugerir item de TODO (campo de status na tabela de sessões). Hoje é controle organizacional. |
| **Portabilidade (V)** | Idem | Prazo razoável | Exportação **`.json`** estruturada da sessão = formato interoperável e legível por máquina. | Cobre parcialmente; sem padrão setorial de interoperabilidade implementado. Não há transmissão direta a outro fornecedor (zero-cloud). |
| **Eliminação dos dados tratados com consentimento (VI)** | Idem; inclui revogação de consentimento | Sem demora; registrar data | **Sessão:** `deletarSessao(int id)` → wipe criptográfico real (`PRAGMA secure_delete=ON` + `VACUUM` + `wal_checkpoint`, FK `ON DELETE CASCADE` purga segmentos + alias_map — ID-152). **Biometria do médico:** `revogarEmbeddingMedico()` zera o template em RAM (`OPENSSL_cleanse`, ID-175) e remove o persistido + `kEmbeddingDataCriacao` (ID-226). | **Guarda obrigatória CFM bloqueia a eliminação do prontuário** (art. 16, I — obrigação legal): dado clínico pode ser legitimamente retido até o fim do prazo (~20 anos; ver `politica_retencao.md`), mesmo após revogação (art. 8 §5). Dados **auxiliares** (biometria, áudio bruto, logs) NÃO têm essa proteção e devem ser eliminados a pedido. Exportações em claro também precisam ser eliminadas. |
| **Informação sobre compartilhamento (VII)** | Idem | Prazo razoável | Resposta padrão: **NENHUM compartilhamento automático** — app 100% offline, zero-cloud, sem telemetria, sem operador/suboperador (ROPA §2, RIPD §1). | Se o controlador exportar e repassar a terceiro manualmente, isso é compartilhamento sob responsabilidade dele e deve ser informado/registrado por ele. |
| **Informação sobre negativa de consentimento (VIII)** | Idem | Prazo razoável | Informar que a recusa de gravação não impede o atendimento (consulta segue sem gravação — `consentimento.md` §5). | — |
| **Revogação do consentimento (art. 8 §5 / art. 18 IX)** | Idem | Sem demora; registrar data | Revogar consentimento + eliminar dados auxiliares (`revogarEmbeddingMedico()` p/ biometria; eliminação da sessão se não houver dever de guarda). | Revogação **não** alcança o que está sob tutela da saúde / guarda CFM. Informar isso ao colher o consentimento (`consentimento.md`). |
| **Oposição ao tratamento (art. 18 §2)** | Idem | Prazo razoável | Cessar o tratamento questionado quando feito sem consentimento e em desacordo com a LGPD; cessar a gravação. | Tratamento amparado em tutela da saúde (art. 11 II f) tem oposição limitada — questão jurídica a validar. |

## 1.3 Procedimento operacional do atendimento ao titular

1. **Recebe** a requisição pelo canal `[...]`. Responsável: `[médico / recepção / DPO]`.
2. **Identifica** o requerente (evitar entregar dado de saúde a terceiro indevido). Responsável: `[...]`.
3. **Localiza** a(s) sessão(ões) do titular no app.
4. **Executa** o direito (acesso/correção/eliminação/...) usando a função técnica da tabela §1.2.
5. **Registra** o pedido, a data e o desfecho (o que tocou o banco entra no `audit_log` via `registrarAudit()`; o pedido em si deve ter registro organizacional do controlador).
6. **Responde** ao titular dentro do prazo (15 dias para acesso; sem demora para os demais), informando eventuais limitações (ex.: guarda CFM).

---

# PARTE 2 — Runbook de Resposta a Incidente de Segurança (Breach)

> **Escopo realista:** o app é desktop, **100% offline**, dado cifrado em repouso (AES-256-GCM) com chave-mestra no keystore do SO. Logo, o vetor de incidente NÃO é "vazamento de servidor", e sim eventos **locais**: cópia do arquivo SQLite, sincronização indevida para nuvem (`~/IDrive`), exportação em claro perdida/roubada, máquina comprometida ou furtada, chave-mestra exposta. O runbook é proporcional a esse modelo de ameaça (ver RIPD §5).

## 2.0 Visão de prazos

| Marco | Prazo de referência | Base |
|---|---|---|
| Contenção imediata | imediata (horas) | boa prática |
| Avaliação preliminar de impacto | `[ex.: 24 h]` | boa prática |
| **Notificação à ANPD** (incidente relevante) | **em até 72 h** da ciência | art. 48; Resolução ANPD CD/ANPD nº 15/2024 (**confirmar versão vigente com advogado**) |
| Comunicação aos titulares afetados | em prazo razoável, sem demora | art. 48 |
| Pós-incidente / revisão do RIPD | `[ex.: 30 dias]` | boa prática / accountability |

> **Decisão jurídica (não decidir sozinho):** o prazo e o critério de "incidente relevante" / "risco ou dano relevante" seguem a regulamentação da ANPD vigente. O CLAUDE.md do projeto cita "ANPD em até 2 dias úteis" e o art. 48 é interpretado como **72 h**; há regulamentação infralegal recente. **Confirmar com advogado o prazo exato e o gatilho antes de operar.** Tratei como 72 h por ser o mais difundido; alinhar com a norma atual.

## 2.1 Etapa 1 — Detecção

| Item | Conteúdo |
|---|---|
| **Quem detecta** | `[médico/usuário]` (suspeita de acesso indevido, furto da máquina), `[suporte técnico]` (anomalia), ou alerta do SO. |
| **Como** | Sinais: máquina/disco furtado ou perdido; `.db` copiado para mídia/nuvem não autorizada; arquivo exportado em claro extraviado; suspeita de malware; falha de keystore; terceiro relatando acesso a dado. |
| **Prazo** | Registrar a **data/hora de ciência** imediatamente — é ela que dispara a contagem das 72 h. |
| **Referência técnica** | Trilha local: `listarAuditLog()` (ID-34) lista operações sensíveis (`CRIAR_SESSAO`, `DELETAR_SESSAO`, `BANCO_CRIADO`) — **não contém PII** por design. Logs operacionais (`Logger`, PII já anonimizada — ID-149/151). Permissões dos arquivos `0600` (ID-211/274) ajudam a descartar leitura por outro usuário local. |

## 2.2 Etapa 2 — Contenção imediata

| Item | Conteúdo |
|---|---|
| **Quem faz** | `[suporte técnico / médico]`, orientado pelo `[DPO]`. |
| **Ações** | (a) **Isolar a máquina** (desconectar de rede/sync; pausar `~/IDrive`). (b) **Suspender o uso do app.** (c) Se houver indício de comprometimento da chave-mestra: **revogar/rotacionar a chave-mestra** no keystore do SO (Secret Service/KWallet) — atenção: a chave É a senha do Argon2id; rotação mal feita torna o banco ilegível (regra KEK-invariante, ID-169) → **fazer com suporte técnico, com backup íntegro antes**. (d) Se a estação for inconfiável e houver risco de exposição contínua, avaliar **eliminação do banco** (`deletarSessao` / wipe) **somente após** preservar cópia forense para apuração. |
| **Prazo** | Imediata (horas). |
| **Referência técnica** | Chave no keystore via QtKeychain (ID-169); wipe criptográfico `deletarSessao` → `secure_delete` + `VACUUM` + `wal_checkpoint` (ID-152); biometria: `revogarEmbeddingMedico()` (`OPENSSL_cleanse`, ID-175). |
| **Cuidado** | **Não destruir evidência antes de avaliar impacto.** Contenção ≠ apagar tudo. Preservar cópia controlada para as etapas 3 e 6. Decisão de wipe definitivo = do controlador. |

## 2.3 Etapa 3 — Avaliação de impacto

| Item | Conteúdo |
|---|---|
| **Quem faz** | `[DPO]` com `[suporte técnico]`. |
| **Avaliar** | (a) **Dados afetados:** transcrição clínica (saúde), áudio bruto, embedding biométrico, metadados de sessão, logs (cruzar com RIPD §3 / ROPA §4). (b) **Estavam cifrados?** Dado em repouso cifrado AES-256-GCM com chave fora do diretório afetado tende a **mitigar fortemente** o risco (dado ininteligível ao agente — relevante para a decisão de notificar). Exportação em claro = sem essa proteção. (c) **Titulares e volume:** quantos pacientes/sessões. (d) **Probabilidade de acesso real ao conteúdo** vs. mera posse de arquivo cifrado. |
| **Prazo** | Preliminar em `[ex.: 24 h]`, antes do prazo de notificação. |
| **Referência técnica** | RIPD §5 (matriz de risco T1–T9 / O1–O5) serve de checklist. `audit_log` ajuda a delimitar quais sessões existiam/foram tocadas. |
| **Saída** | Classificação: **incidente relevante** (pode acarretar risco/dano relevante aos titulares → notifica ANPD + titulares) **ou** não relevante (registra internamente). **Critério jurídico a validar com advogado.** |

## 2.4 Etapa 4 — Notificação à ANPD

| Item | Conteúdo |
|---|---|
| **Quem faz** | `[controlador]` por meio do `[DPO]`. |
| **Quando** | **Em até 72 h** da ciência, se classificado como relevante (art. 48; confirmar prazo/critério com a regulamentação ANPD vigente — ver §2.0). |
| **Conteúdo mínimo** | Descrição da natureza dos dados afetados; informações sobre os titulares envolvidos; medidas técnicas e de segurança adotadas (criptografia, keystore — RIPD §6.1); riscos relacionados; medidas adotadas/em adoção para reverter ou mitigar. Indicar que o dado em repouso é cifrado quando for o caso. |
| **Canal** | Canal oficial da ANPD `[verificar formulário/peticionamento vigente]`. |
| **Referência técnica** | Evidências de mitigação: AES-256-GCM, chave no keystore (ID-169), Argon2id+HKDF+RAND_bytes (ID-90/236), expurgo seguro (ID-152), permissões 0600 (ID-211/274), anonimização de logs (ID-149/151), arquitetura offline. |

## 2.5 Etapa 5 — Comunicação aos titulares

| Item | Conteúdo |
|---|---|
| **Quem faz** | `[controlador]` (médico/clínica), apoio `[DPO]`. |
| **Quando** | Em prazo razoável (sem demora) quando houver risco/dano relevante aos titulares. Pode ser dispensada/atenuada se o dado afetado estava cifrado e ininteligível — **avaliar com advogado**. |
| **Como** | Pelo canal de contato `[...]` (e-mail/telefone) que o titular conhece; em linguagem clara e acessível. |
| **Conteúdo mínimo** | O que aconteceu (natureza do incidente); quais dados podem ter sido afetados; quando ocorreu/foi detectado; quais riscos para o titular; o que o controlador fez para mitigar; o que o titular pode fazer; canal para dúvidas/exercício de direitos. **Sem expor PII de outros titulares na comunicação.** |
| **Referência técnica** | Lista de titulares afetados derivada da avaliação de impacto (§2.3); usar canal/contatos do prontuário do controlador (não há diretório de contato no app). |

## 2.6 Etapa 6 — Remediação e melhoria

| Item | Conteúdo |
|---|---|
| **Quem faz** | `[suporte técnico]` + `[CISO interno/Narciso]` para o lado técnico de segurança. |
| **Ações** | Corrigir a causa raiz: rotacionar chave-mestra com migração KEK-invariante correta (ID-169); reforçar permissões/armazenamento; revisar regras de sync (`~/IDrive` não deve receber exportações em claro — T7/T8); reforçar controle de acesso da estação (T9); aplicar atualizações. Restaurar dado de backup íntegro cifrado se houve perda (rotação de backups, ID-46). |
| **Prazo** | `[definir conforme severidade]`. |
| **Referência técnica** | Backups de emergência cifrados em rotação (ID-46); chave no keystore (ID-169); SBOM CycloneDX (ID-246) para checar componentes vulneráveis na causa raiz. |

## 2.7 Etapa 7 — Pós-incidente

| Item | Conteúdo |
|---|---|
| **Quem faz** | `[DPO]` + CLO interno (Cláudio) + `[CISO/Narciso]`. |
| **Ações** | Documentar a linha do tempo completa; lições aprendidas; **revisar o RIPD** (`ripd_dpia.md` — atualizar matriz de risco §5 e medidas §6); atualizar este runbook; treinar a equipe; avaliar se a política de retenção/expurgo precisa de ajuste; arquivar a notificação ANPD e a comunicação aos titulares como evidência de accountability (art. 6 X). |
| **Prazo** | `[ex.: até 30 dias após o fechamento]`. |
| **Referência técnica** | Entrada de fechamento no registro de incidentes; cruzar com `audit_log` (ID-34) e logs anonimizados; alimentar o dossiê de auditoria (`internal-auditor`). |

---

## 3. Registro de incidentes (modelo)

| Campo | Valor |
|---|---|
| ID do incidente | `[INC-AAAA-NN]` |
| Data/hora de ciência | `[...]` (dispara as 72 h) |
| Quem detectou | `[...]` |
| Descrição | `[...]` |
| Dados/titulares afetados | `[...]` |
| Dado estava cifrado? | `[sim/não]` |
| Classificação (relevante?) | `[sim/não]` |
| Notificou ANPD? | `[sim/não — data]` |
| Comunicou titulares? | `[sim/não — data]` |
| Causa raiz | `[...]` |
| Remediação | `[...]` |
| Revisão do RIPD | `[link/data]` |
| Responsável pelo fechamento | `[...]` |

---

## 4. Pendências jurídicas / decisões do líder (não decidir sozinho)

1. **Prazo e gatilho de notificação à ANPD:** confirmar com advogado a regulamentação vigente (art. 48 + Resolução CD/ANPD — 72 h vs. "2 dias úteis" citado no CLAUDE.md) e o critério de "incidente relevante / risco ou dano relevante".
2. **Dado cifrado dispensa ou atenua a comunicação ao titular?** Definir juridicamente o efeito da criptografia em repouso sobre o dever de comunicar.
3. **Canal de contato do titular** (art. 41): preencher e publicar (hoje placeholder — risco O4 do RIPD).
4. **Direito de bloqueio sem flag técnica:** decidir se vira controle só organizacional ou se abre item de TODO para flag de status na tabela de sessões.
5. **Eliminação vs. guarda CFM:** confirmada na PARTE 1, mas o prazo exato do prontuário depende da norma CFM vigente (ver `politica_retencao.md`).
6. **Quem assume os papéis** `[médico / DPO / suporte técnico]` em cada etapa do runbook — definição do controlador.
7. **Decisão de wipe definitivo do banco em contenção:** sempre do controlador, e somente após preservar cópia forense.

---

## 5. Histórico de revisão

| Data | Versão | Autor | Mudança |
|------|--------|-------|---------|
| 2026-06-02 | 0.1 (rascunho) | CLO interno (Cláudio) | Criação (ID-223). PARTE 1 (direitos do titular art. 18, mapeados às funções reais `deletarSessao`, `revogarEmbeddingMedico`, `expurgarSessoesAntigas`, `audit_log`/`listarAuditLog`) + PARTE 2 (runbook de breach em 7 etapas). Pendente validação por advogado/DPO e preenchimento dos placeholders. |
