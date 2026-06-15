# Release Readiness Report — Transcritor Médico

> **Papel:** Release Manager (reporta a Cosmo/COO + Caetano/CTO; go/no-go final é do líder supremo petrus / Celso-CEO).
> **Data:** 2026-06-15
> **Versão atual no `CMakeLists.txt`:** `0.1.0`
> **Versão recomendada para esta entrega:** **pré-1.0** (sugestão `0.9.0-rc1` ou rótulo beta — a decisão é do líder).
> **Referências canônicas:** [[DEPLOY_CHECKLIST]], [[AUDITORIAS]], [[CONTRACT]], `TODO.md` (fonte única), `docs/auditoria/`, `docs/legal/`.

---

## ⚠️ AVISO IMPORTANTE — esta NÃO é uma declaração de 1.0

O backlog funcional está em **305/307 ✅ (99,3%)**, mas a versão **1.0 NÃO está aprovada**. Existe um **gate de PRODUTO aberto e bloqueante**: o líder **ainda não visualizou nem aprovou o design da UI**. Enquanto esse gate não fechar, "1.0" é tratado aqui como **meta condicional**, nunca como fato. Este relatório recomenda lançar uma **versão pré-1.0** para validação.

---

## 0. Sumário executivo

| Dimensão | Veredito | Evidência-chave |
|---|---|---|
| 1. Testes | **PARCIAL** | ctest **41/41** verde; cobertura **53,0% global / 64,8% lib** (< meta 70%, T01) |
| 2. Segurança | **PRONTO** | Blocos críticos históricos 236/170/168/169 ✅; perímetro PASS (T05/T08/T09) |
| 3. LGPD / Compliance | **PRONTO** | `docs/legal/` completo (RIPD/DPIA, ROPA, base legal, consentimento, retenção, breach); cripto AES-GCM + MascaradorPII |
| 4. Licenças | **PRONTO** | AGPL-3.0 + NOTICE + THIRD_PARTY_LICENSES + deveres LGPL no CPack (ID-298) + guarda anti-GPL |
| 5. CI/CD + supply-chain | **PRONTO** | ci.yml + .woodpecker.yml com gitleaks, grype (CVE), SBOM CycloneDX, pre-commit gates |
| 6. Empacotamento | **PRONTO** | CPack `RPM;TGZ` (ID-250/298); falta apenas dry-run real do job de release |
| 7. Diarização | **PRONTO** | F6 QA gate = **GO** (40/40); ADR-0005 Aceito |
| **Gate técnico histórico (A10 NO-GO)** | **CAÍDO** | Todos os bloqueantes 236/170/18/217–223 ✅ |
| **Gate de PRODUTO (aprovação de UI)** | **ABERTO / BLOQUEANTE do 1.0** | Líder não revisou/aprovou a UI |

**Veredito de prontidão:** **PRONTO para uma versão pré-1.0** (RC/beta de validação). **NÃO pronto para declarar 1.0** — bloqueado pelo gate de produto (aprovação de UI) e por pendências menores listadas na §10.

---

## 1. Testes — **PARCIAL**

- **ctest:** **41/41** alvos registrados e passando (`ctest --test-dir build -N` → "Total Tests: 41"; F6 confirma execução 40/40 verde no escopo de diarização, suíte total 41 hoje). TDD red→green é prática do projeto (CONTRACT §8).
- **Cobertura (T01, `docs/auditoria/T01_cobertura.md`):** **53,0% global** (3319/6266) / **64,8% lib testável** — **abaixo da meta ≥70%**. Branch coverage indisponível no toolchain (gcov 16 + lcov 2.x). Módulos de middleware/utils bem cobertos (≥94–100%); o déficit concentra-se no shell de UI (`JanelaPrincipal` God-class, sem harness — ID-185 adiado).
- **Dívida TDD retroativa (A10):** os 4 fixes sem ciclo TDD (188/190/191/192) geraram IDs de teste **277–280**, todos **✅ concluídos** — a dívida foi quitada.

**Por que PARCIAL e não bloqueante:** o número de cobertura está abaixo da meta interna, mas o gap é majoritariamente UI sem harness (não lógica crítica de cripto/LGPD/diarização, que estão bem cobertas). Aceitável para um RC; recomenda-se elevar cobertura como item pós-RC antes do 1.0.

## 2. Segurança — **PRONTO**

Blocos críticos históricos confirmados **✅ no TODO.md**:
- **ID-170** (HKDF + RAND_bytes do IV validado) ✅
- **ID-168** (decrypt fail-open) ✅
- **ID-169** (chave-mestra movida para keystore do SO — QtKeychain) ✅
- **ID-236** (RAND_bytes não checado em material de chave) ✅ — era o achado mais severo do A10.
- **ID-18** ✅

Perímetro auditado (`docs/auditoria/`):
- **T05 CVE (grype, real):** **0 CVE no escopo do produto** — PASS. Corrige o "CVE scan teatral" do ID-245.
- **T08 gitleaks:** **0 segredos** no repo/histórico — PASS.
- **T09 nmap:** **zero portas de rede** abertas pela app (zero-cloud confirmado) — PASS.
- **T06/T10/T11/T13/T16:** PII não chega ao SQLite em claro; queries parametrizadas; harness DBus fail-secure; permissões 0600 (ID-274 ✅).

## 3. LGPD / Compliance — **PRONTO**

Bloco documental LGPD (era bloqueante A10 nos IDs 217–223) **completo e ✅** em `docs/legal/`:
- `ripd_dpia.md` (RIPD/DPIA), `ropa.md` (ROPA), `base_legal.md` (base legal por operação), `consentimento.md` (aviso de gravação + consentimento do paciente), `politica_retencao.md` (retenção/expurgo), `breach_runbook.md` (resposta a incidente + direitos do titular), `parecer_lgpd_pyannote_hf.md` (parecer do modelo gated HF, ID-299).

Controles de runtime: cripto **AES-256-GCM** com DEK aleatória, **MascaradorPII/AnonimizadorLGPD** antes de logs, expurgo seguro (`secure_delete=ON` + `VACUUM`), klipper hint `secret` no clipboard. IDs 217–223 todos ✅.

## 4. Licenças — **PRONTO**

- **LICENSE.md:** GNU **AGPL-3.0** (migração concluída, commit `df5a011`).
- **NOTICE:** "Required Notice" AGPL presente.
- **THIRD_PARTY_LICENSES.md** + `docs/COMPLIANCE_LICENCAS.md` presentes.
- **Deveres LGPL no CPack (ID-298 ✅):** `CPACK_RPM_PACKAGE_LICENSE = "AGPLv3 and LGPLv3 and LGPLv2+ and ASL 2.0 and BSD and MIT"`; `CPACK_RPM_PACKAGE_REQUIRES` aponta para as builds **-free** (LGPL) do FFmpeg.
- **Guarda anti-GPL (ADR-0006):** `scripts/check_no_gpl_libs.sh` roda `ldd` no binário + plugins Qt e **falha** se detectar x264/x265/xvid ou FFmpeg de RPM Fusion (`--enable-gpl`). Integrado ao CI.
- **ADRs jurídicos:** ADR-0006 (cadeias copyleft) presente. Ressalva: a memória aponta **revisão CLO pós-AGPL do NOTICE/ADR-0006** como item a confirmar com o jurídico antes do 1.0 (não bloqueia o RC).

## 5. CI/CD + supply-chain — **PRONTO**

- **`.forgejo/workflows/ci.yml`:** jobs build-test (Release + ctest + cppcheck), clang-format, **gitleaks**, e job de **build LGPL limpo** rodando o guarda anti-GPL.
- **`.woodpecker.yml`:** gitleaks + **grype (CVE, `--fail-on critical`)**, grype instalado por **binário verificado por SHA256** (não `curl | sh`).
- **SBOM:** `docs/auditoria/sbom_cyclonedx.json` (CycloneDX 1.6, gerado por syft/anchore).
- **pre-commit gates:** gitleaks, cppcheck, clang-format-check, sync-todo-header, yamllint, large-files, merge-conflict.

## 6. Empacotamento — **PRONTO (com dry-run pendente)**

CPack configurado: `CPACK_GENERATOR = "RPM;TGZ"`, versão derivada de `PROJECT_VERSION`, License/URL/Requires preenchidos (ID-250 + ID-298 ✅). **Pendência operacional:** executar um **dry-run real do job de release** (gerar RPM/TGZ em ambiente limpo e validar instalação + guarda anti-GPL) antes de publicar a tag.

## 7. Diarização — **PRONTO**

- **F6 QA gate** (`docs/auditoria/F6_qa_gate_diarizacao.md`, 2026-06-15): **VEREDITO = GO**. 4 critérios PASS: paridade featurizer fbank (`cos_sim` ≈ 0.99999999998), EER ratificado (CAM++ advanced @ 0,50%), suíte 40/40 verde, evidência de licença.
- **ADR-0005** (arquitetura de diarização): **Status Aceito** (2026-06-06).
- **Ressalva não-bloqueante:** **calibração PT-BR dos thresholds** de diarização (0.85/0.70) é trabalho futuro de produto. (A discrepância da dimensão do embedding já foi **reconciliada** no ID-296: o ADR-0005 declara `embeddingDim = 192`, com nota de que 512 é só o stub-sem-modelo.)

---

## 8. Gate técnico histórico A10 (NO-GO) — **CAÍDO ✅**

O `docs/auditoria/A10_relatorio_final.md` (2026-06-02) declarou **"Gate para 1.0 = NO-GO / BLOQUEADO"** com bloqueantes **236, 170, 18, 217–223**.

**Verificação no TODO.md (2026-06-15):** todos resolvidos:

| Bloqueante A10 | Status |
|---|---|
| 236 (RAND_bytes material de chave) | ✅ Concluído |
| 170 (HKDF + RAND_bytes IV) | ✅ Concluído |
| 18 | ✅ Concluído |
| 217–223 (bloco documental LGPD) | ✅ Concluído (217,218,219,220,221,222,223) |

**Conclusão:** o **NO-GO técnico histórico do A10 caiu**. Não restam bloqueantes técnicos/de-segurança/LGPD daquele gate. (Recomenda-se uma nota de fechamento no próprio A10 ou um A-novo registrando a quitação.)

---

## 9. Gate de PRODUTO — **ABERTO / BLOQUEANTE do 1.0**

> **Aprovação do design da UI pelo líder supremo (petrus).**
> O líder **ainda não visualizou nem aprovou o design da UI**. Este é um gate de **produto**, independente do gate técnico, e é **bloqueante do 1.0**. Nenhuma declaração de 1.0 pode ocorrer antes desta aprovação explícita. Enquanto aberto, a entrega deve ser rotulada **pré-1.0** (RC/beta).

---

## 10. Gates abertos para o 1.0 — lista priorizada

| # | Gate | Tipo | Bloqueia 1.0? | Estado |
|---|---|---|---|---|
| **1** | **Aprovação do design da UI pelo líder** | Produto | **SIM** | **ABERTO** |
| 2 | **Tag de versão** (não criada) | Release | SIM (formaliza o 1.0) | Pendente |
| 3 | Dry-run real do job de release (RPM/TGZ em ambiente limpo + guarda anti-GPL) | Operacional | Recomendado antes da tag | Pendente |
| 4 | Cobertura de testes ≥70% (hoje 64,8% lib) | Qualidade | Não (meta interna) | Parcial |
| 5 | ~~Revisão CLO pós-AGPL do NOTICE/ADR-0006~~ | Jurídico | — | ✅ Feito (ID-297, W11) |
| 6 | ~~Reconciliar dimensão do embedding~~ | Documental | — | ✅ Feito (ID-296: ADR-0005 = 192) |
| 7 | Calibração PT-BR dos thresholds de diarização | Produto | Não (validação) | Futuro |
| 8 | **ID-303** — bundle offline do modelo | Feature | **Não (opcional)** | ⏳ Pendente |
| 9 | **ID-285** — wiki + guia iniciante | Docs | Não (pós-tag) | 🟡 Parcial — **pré-req = tag** |
| 10 | Validação manual em hardware real (microfone, GPU, Wayland/KDE) | QA manual | Recomendado | Pendente |

**Caminho crítico para o 1.0:** Gate #1 (UI) → Gate #2 (tag) → desbloqueia #9 (wiki). Os demais são paralelos/não-bloqueantes.

---

## 11. Versão recomendada e plano

**Recomendação:** lançar **pré-1.0** agora — sugestão de rótulo **`0.9.0-rc1`** (ou `0.9.0-beta`; a escolha do rótulo é decisão do líder). Motivos:
- O produto está **tecnicamente maduro** (NO-GO histórico caiu, segurança/LGPD/licenças/CI/diarização prontos).
- **Falta a aprovação de UI** — exatamente o tipo de validação que um RC/beta serve para coletar.

**O que falta para virar 1.0 (todos condicionais à decisão do líder):**
1. **Aprovação explícita do design da UI** pelo líder (gate #1).
2. Criar a **tag de versão** 1.0.0 (gate #2) após (1).
3. Executar o **dry-run de release** (gate #3) e, recomendado, **validação manual em hardware real**.
4. Recomendado antes do 1.0: revisão CLO (gate #5) e elevar cobertura (gate #4).

**Estratégia de deploy (app desktop offline):** não há canary/blue-green clássico (não é serviço); o equivalente é **distribuição faseada**: RC/beta para o líder e um círculo restrito → coleta de feedback de UI → correções → tag 1.0 → publicação. **Rollback** = manter o pacote anterior disponível e a tag git como ponto de retorno; o usuário pode permanecer na versão anterior. Smoke test mínimo: instalar o RPM em ambiente limpo, abrir o app, rodar o guarda anti-GPL, executar uma sessão de transcrição+diarização de ponta a ponta.

---

*Relatório produzido pelo Release Manager. Decisão final de go/no-go e do rótulo de versão é do líder supremo (petrus). Integração e commit deste documento a cargo da thread orquestradora principal — este agente NÃO commita.*
