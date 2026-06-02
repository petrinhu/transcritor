# Política de Retenção e Expurgo de Dados

> **AVISO JURÍDICO.** Documento de orientação técnica do CLO interno (Cláudio) para alinhamento com advogado humano. NÃO constitui aconselhamento jurídico vinculante. Os prazos abaixo são propostas de reconciliação entre normas do CFM e a LGPD e DEVEM ser validados por profissional habilitado antes de aplicação real. Campos entre colchetes `[...]` são placeholders.

Esta política concilia dois deveres em tensão: a **obrigação de guarda do prontuário** (normas do CFM) e a **minimização / limitação temporal** da LGPD (art. 6 III e art. 16). Documentos correlatos: `base_legal.md`, `ropa.md`, `ripd_dpia.md`, `consentimento.md`.

---

## 1. As duas normas em tensão

### 1.1 CFM — guarda do prontuário

- **Resolução CFM nº 1.821/2007** estabelece o prazo **mínimo de 20 anos**, a contar do último registro, para a guarda do prontuário médico (em meio digital com sistema que atenda requisitos de segurança — SBIS/CFM). Há entendimentos e atualizações posteriores que orientam a guarda permanente para registros digitais; **confirmar a norma vigente e sua versão atual com advogado**.
- Razão: o prontuário é documento de defesa do médico e de continuidade do cuidado; sua eliminação precoce pode configurar infração ética e fragilizar defesa em demandas.

### 1.2 LGPD — minimização e término do tratamento

- **art. 6, III (minimização):** tratar apenas o necessário.
- **art. 16:** os dados devem ser **eliminados após o término do tratamento**, ressalvadas hipóteses de conservação, entre elas **art. 16, I — cumprimento de obrigação legal ou regulatória** pelo controlador.

### 1.3 Reconciliação (orientação técnica, a validar)

A guarda do prontuário pelo prazo do CFM é exatamente a hipótese do **art. 16, I** da LGPD (obrigação legal/regulatória). Logo, **não há conflito real para o dado clínico**: a LGPD autoriza reter o prontuário pelo prazo regulatório do CFM. A minimização incide sobre **dados auxiliares** que NÃO integram o prontuário (biometria de voz, áudio bruto, logs), os quais devem ter prazo **menor**, vinculado apenas à sua finalidade técnica.

Princípio reitor: **retém-se pelo maior prazo só o que a norma de saúde exige; o resto segue a minimização.**

---

## 2. Tabela de retenção por categoria de dado

| Categoria | Integra o prontuário? | Prazo proposto | Base legal da retenção | Método de expurgo | Chave de config |
|-----------|----------------------|----------------|------------------------|-------------------|-----------------|
| **Transcrição textual** (conteúdo clínico) | Sim | **Prazo CFM** (mín. ~20 anos; confirmar norma vigente) | LGPD art. 16, I (obrigação legal/regulatória — guarda de prontuário CFM) | `expurgarSessoesAntigas()` — `secure_delete` + `VACUUM` + FK CASCADE (ID-47/152) | `SK::kRetencaoDias` (`lgpd/retencao_dias`) |
| **Áudio bruto** da consulta | Não necessariamente | **Curto** — só até validar a transcrição. Proposta: `[ex.: 7–30 dias]` ou apagar logo após gerar/conferir o texto | LGPD art. 6 III (minimização); não há obrigação CFM de guardar o áudio | Mesmo expurgo de sessão; idealmente não persistir o áudio bruto | (ligado à sessão; avaliar campo próprio) |
| **Embedding biométrico de voz** (DoctorLock) | Não | **Enquanto o perfil estiver ativo**; expiração opcional configurável; revogável a pedido | LGPD art. 11 II "a" (consentimento) / segurança; prazo DECLARADO (art. 5 II, art. 16) | `revogar...` + expiração por `embeddingExpirado()`; remoção de `kEmbeddingDataCriacao` (ID-226) | `SK::kEmbeddingRetencaoDias` (`lgpd/embedding_retencao_dias`) |
| **Metadados de sessão** (nome médico cifrado, timestamps, confirmação de consentimento) | Acessório ao prontuário | Acompanha o prazo da transcrição da mesma sessão | Idem transcrição (acessoriedade) | Apagados junto da sessão (FK CASCADE) | `SK::kRetencaoDias` |
| **Logs operacionais** | Não | **Curto** — `[ex.: 30–90 dias]` | LGPD art. 6 III; PII já anonimizada (ID-149/151) | Rotação/limpeza de log (a definir) | `[a definir]` |
| **Backups de emergência cifrados** | Cópia de segurança | Em rotação (N slots; default 3); expurgados ao serem sobrescritos | Continuidade/segurança | Rotação por slots (ID-46) | `SK::kNumBackupSessoes` (`autosave/num_backups`) |

> **Atenção (decisão do usuário/advogado):** os prazos curtos marcados `[...]` são propostas. NÃO defini-los sozinho — confirmar valores com o controlador/advogado antes de configurar em produção.

---

## 3. Como configurar no app

### 3.1 Retenção de sessões clínicas — `SK::kRetencaoDias`

- Chave QSettings: **`lgpd/retencao_dias`**.
- Semântica (conforme `include/utils/settings_keys.hpp`, ID-47):
  - `0` (**default**) = **SEM** expurgo automático (retém indefinidamente);
  - `N > 0` = na abertura do banco (`abrirBanco()`), apaga sessões com data **maior que N dias**.
- O expurgo reusa `deletarSessao` → wipe criptográfico real (`secure_delete=ON` + `VACUUM` + `wal_checkpoint`), **não** DELETE lógico.
- **Cuidado clínico:** para alinhar ao prazo CFM, `N` deve corresponder a **~20 anos em dias** (ex.: `7305`), e **não** a um valor baixo que apagaria prontuário ainda dentro do prazo legal. Manter `0` é seguro contra perda; a expiração deve ser escolha explícita e informada.

### 3.2 Retenção do template biométrico — `SK::kEmbeddingRetencaoDias`

- Chave QSettings: **`lgpd/embedding_retencao_dias`**.
- Semântica (ID-226):
  - `0` (**default seguro**) = sem expiração automática (mantém enquanto o médico estiver cadastrado);
  - `N > 0` = template considerado **expirado** quando `(agora - kEmbeddingDataCriacao) > N dias`.
- `kEmbeddingDataCriacao` (ISO-8601) é o relógio de referência; ausente ⇒ `embeddingExpirado()` retorna `false` (fail-secure: não expira origem desconhecida).
- Revogação acionável pelo titular (médico) remove o embedding e a data — atende art. 18 VI.

### 3.3 Recomendação de defaults

| Chave | Default técnico atual | Recomendação clínica |
|-------|----------------------|----------------------|
| `lgpd/retencao_dias` | `0` (sem expurgo) | Manter `0` OU alinhar ao prazo CFM (~20 anos). **Não** usar valores baixos para dado clínico. |
| `lgpd/embedding_retencao_dias` | `0` (sem expiração) | Definir `N` conforme consentimento do médico (ex.: revisão periódica do perfil). |

---

## 4. Eliminação a pedido do titular (art. 18 VI) vs. guarda obrigatória

- O titular pode pedir eliminação. Porém, dado clínico sob **obrigação de guarda CFM (art. 16, I)** pode ser **legitimamente retido** até o fim do prazo, mesmo após revogação de consentimento (art. 8 §5 / art. 16). Isso deve ser **informado ao titular** ao colher o consentimento (ver `consentimento.md`).
- Dados **auxiliares** (biometria, áudio bruto, logs) **não** têm essa proteção de guarda e **devem** ser eliminados a pedido.
- Toda eliminação usa o **wipe criptográfico real** já implementado (ID-152), não DELETE lógico.

---

## 5. Pendências jurídicas (exigem advogado real)

1. **Confirmar a norma CFM vigente e o prazo exato** (Res. 1.821/2007 e atualizações; guarda de 20 anos vs. permanente para meio digital).
2. **Status do áudio bruto:** integra o prontuário ou é insumo descartável? Define seu prazo.
3. **Prazos curtos** de áudio bruto e logs (valores em `[...]`).
4. **Reconciliação revogação × guarda obrigatória** — texto a constar no termo de consentimento.
5. Se a clínica adotar **guarda permanente**, revisar a semântica de `kRetencaoDias` para evitar expurgo indevido de prontuário.

---

## 6. Histórico de revisão

| Data | Versão | Autor | Mudança |
|------|--------|-------|---------|
| 2026-06-02 | 0.1 (rascunho) | CLO interno (Cláudio) | Criação da política de retenção. Reconciliação CFM × LGPD; mapeamento às chaves `kRetencaoDias` e `kEmbeddingRetencaoDias`. Pendente validação por advogado e definição de prazos curtos. |
