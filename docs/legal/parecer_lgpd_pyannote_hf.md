# Parecer LGPD — Modelo `pyannote/segmentation-3.0` gated no HuggingFace (ID-299)

> **AVISO.** Orientação técnica de compliance do CISO (Narciso) para alinhamento com advogado humano e com o CLO (Cláudio). NÃO é aconselhamento jurídico vinculante. As conclusões dependem de validação por profissional habilitado antes de uso em produção com dado real de paciente.

- **Item:** ID-299 (Onda W11), prioridade L-3.
- **Data:** 2026-06-15.
- **Escopo:** download do modelo de diarização gated no HF; riscos de (1) token HF como dado pessoal (art. 5 I) e (2) transferência internacional (art. 33).
- **Cross-ref:** `docs/legal/base_legal.md`, `docs/legal/ropa.md` (§8), `docs/legal/ripd_dpia.md`, `docs/COMPLIANCE_LICENCAS.md`, `docs/adr/0005-arquitetura-diarizacao.md`.

---

## 1. Veredito (resumo executivo)

**Transferência internacional de dado pessoal do TITULAR (paciente/médico) para fora do Brasil: NÃO.** Evidência no código abaixo. O risco que o ID-299 assume é **MENOR do que o enunciado** — não há fluxo de PII do titular cruzando fronteira. O único tráfego é **download anônimo de artefato (blob público)** via GET HTTPS, sem envio de qualquer dado pessoal de paciente.

Dois ajustes factuais relevantes apurados na investigação:

1. **O modelo de diarização de PRODUÇÃO não é o pyannote gated.** O artefato baixado em runtime com `id = "diarizacao"` é o **CAM++ advanced (3D-Speaker, Apache-2.0)**, hospedado em **GitHub Releases** (`k2-fsa/sherpa-onnx`), NÃO no HF gated. Ver `gerenciador_modelos.cpp:102-104`.
2. **O `pyannote/segmentation-3.0` não é baixado pelo app em runtime.** Ele entra como **port C++ ONNX já convertido** (`SegmentadorPyannote`, `segmentador_pyannote.cpp`). Não há entrada de URL para o `.onnx` do pyannote nem no `engines.json` nem no `gerenciador_modelos.cpp`. O contato com o repo gated, se ocorre, é uma etapa de **build/empacotamento do desenvolvedor**, não do app no campo.

Logo, o "token HF" e o "servidor HF (EUA)" são preocupações do **fluxo de obtenção do artefato pelo desenvolvedor**, não do tratamento de dado do titular pelo produto.

---

## 2. Caracterização do fluxo real (evidência de código)

### 2.1 O download NÃO envia token nem dado pessoal

`src/backend/gerenciador_modelos.cpp:444-458` — a request de download seta apenas:

- `User-Agent: voice-medical-transcriber/0.1`
- `Range: bytes=N-` (apenas em resume)
- `RedirectPolicy = NoLessSafeRedirectPolicy` (mantém HTTPS no salto)

**Não há `Authorization`, `Bearer`, `hf_token` nem qualquer header de autenticação.** Grep por `Authorization|Bearer|token|HUGGINGFACE` no `src/` retorna **zero** ocorrências de envio de credencial. O método HTTP é `GET` puro (`manager->get(request)`), download unidirecional: o app **recebe** um blob, não **envia** nada além do User-Agent e (eventualmente) um Range.

### 2.2 As URLs do catálogo são públicas e sem gate

`resources/engines.json` — todos os modelos STT apontam para `huggingface.co/ggerganov/whisper.cpp/...` (repo **público, não-gated**). O modelo de diarização (`gerenciador_modelos.cpp:96-105`) aponta para **GitHub Releases** (`github.com/k2-fsa/sherpa-onnx/...`). Nenhuma URL gated do `pyannote/segmentation-3.0` é embutida.

### 2.3 Zero-cloud durante a consulta

Confirmado por contexto factual estabelecido (auditoria T09: nmap, 0 portas abertas) e por `ropa.md:102-103` ("Compartilhamento com terceiros: NENHUM; Transferência internacional art. 33: NÃO se aplica"). O único tráfego de rede do app é o download de modelos no **Wizard de setup** — nunca durante a consulta clínica, e nunca carregando áudio/transcrição/PII.

### 2.4 Natureza do dado que trafega

O blob baixado é um **arquivo de pesos de rede neural** (`.bin`/`.onnx`). Não é, não contém e não deriva de dado pessoal de nenhum titular. É artefato de software genérico, idêntico para todos os usuários, verificado por SHA-256 (`model_checksum.cpp`).

---

## 3. Enquadramento jurídico

### 3.1 Art. 5, I (dado pessoal) — o token HF

- **Para o TITULAR (paciente):** **não aplica.** O token HF, se existir, é da conta do **desenvolvedor/médico** que obtém o artefato, nunca do paciente. Nenhum dado de paciente está vinculado a qualquer token.
- **Para o DESENVOLVEDOR/MÉDICO:** o token HF **é** dado pessoal dele (vincula download a conta nominal). Mas:
  - O app de campo **não usa token** (§2.1) — então o produto distribuído não trata esse dado.
  - Se o token for usado, é **na máquina do desenvolvedor, fase de build**, fora do escopo do tratamento de dado de paciente. É higiene de segredo do desenvolvedor (não commitar `HUGGINGFACE_TOKEN`, usar env var/keystore), **não** um tratamento LGPD do produto.
- **Conclusão:** o token NÃO é vetor de risco LGPD para o titular. É, no máximo, **gestão de segredo de desenvolvimento** (escopo do `security-engineer`, não do controlador de dados de paciente).

### 3.2 Art. 33 (transferência internacional) — o download

O art. 33 disciplina a **transferência de DADO PESSOAL** para país estrangeiro. O gatilho é a **saída de dado pessoal** do território nacional. No fluxo do app:

- **Não há dado pessoal saindo.** O app faz **download** (recebe blob), não **upload**. Nenhum áudio, transcrição, embedding ou metadado de paciente é enviado a servidor estrangeiro.
- Baixar um artefato público de um servidor nos EUA é **consumo de conteúdo**, não transferência internacional de dado pessoal — juridicamente equivalente a baixar uma biblioteca de software ou atualização. Não dispara art. 33.
- **Conclusão:** art. 33 **NÃO se aplica** ao download de modelo, exatamente como já registrado em `ropa.md:103`. O registro existente está correto e este parecer o **confirma e fundamenta**, sem necessidade de alterá-lo.

### 3.3 Distinção dos sujeitos de risco (síntese)

| Vetor | Sujeito | É risco LGPD do titular? | Onde mora o risco real |
|---|---|---|---|
| Token HF | Desenvolvedor/médico | **Não** | Gestão de segredo de build (security) |
| Download do blob (servidor EUA) | Artefato genérico | **Não** (não há PII saindo) | Disponibilidade/integridade do download (SHA-256 já cobre) |
| Áudio/transcrição do paciente | Titular | Seria, mas **não trafega** | Zero-cloud já neutraliza |

---

## 4. Opções de mitigação (ranqueadas)

Mesmo o risco LGPD sendo baixo, há motivos **não-LGPD** para tratar o gate do pyannote: dependência de conta de terceiro no build, reprodutibilidade, soberania de fornecimento e disponibilidade. Opções:

### Opção A — Bundle do modelo offline no instalador *(recomendada)*
Embarcar o `.onnx` do pyannote (e idealmente o CAM++) no próprio pacote de distribuição / primeira execução, verificado por SHA-256.
- **Prós:** elimina 100% o gate HF em runtime; reforça o pilar zero-cloud (zero tráfego de rede no setup também); reprodutível; sem dependência de conta de terceiro; alinhado ao contrato "modelos baixados pelo Wizard" pode virar "modelos já presentes". Remove qualquer discussão art. 33 do produto.
- **Contras:** instalador maior; verificar compatibilidade de licença para REDISTRIBUIÇÃO (pyannote/segmentation-3.0 é MIT → redistribuível com atribuição; CAM++ é Apache-2.0 → idem). Já há base em `COMPLIANCE_LICENCAS.md`; CLO/`compliance-legal` confirma atribuição.
- **Esforço:** baixo-médio (empacotamento + verificação de checksum, que já existe).

### Opção B — Mirror nacional / self-hosted do artefato
Hospedar o `.onnx` em servidor próprio (BR) e apontar a URL do catálogo para lá.
- **Prós:** controle total da disponibilidade; opcionalmente origem nacional (encerra qualquer dúvida de fronteira); sem gate.
- **Contras:** custo/manutenção de infra; vira ponto único de falha; ainda é download de rede (não reforça zero-cloud tanto quanto A); responsabilidade de redistribuição igual à A.
- **Esforço:** médio (infra + processo de atualização/checksum).

### Opção C — Manter HF com salvaguarda documentada + base legal
Continuar como está, registrando formalmente que: não há token no app, não há PII saindo, art. 33 não aplica.
- **Prós:** zero trabalho de engenharia; este parecer já é a salvaguarda documental.
- **Contras:** mantém dependência operacional de conta/gate de terceiro na fase de build; menor robustez de fornecimento; depende de o desenvolvedor não vazar token. Não resolve a fricção de obtenção do artefato gated.
- **Esforço:** mínimo (apenas documental — já entregue aqui).

### Opção D — Trocar `pyannote/segmentation-3.0` por alternativa não-gated equivalente
Substituir o modelo de segmentação por equivalente ONNX não-gated (ex.: variantes de segmentação já redistribuídas em releases públicas tipo sherpa-onnx, mesma fonte do CAM++).
- **Prós:** elimina o gate na raiz; unifica a origem dos modelos (GitHub Releases) com o CAM++.
- **Contras:** **re-validação técnica obrigatória** — a arquitetura (ADR-0005) e a paridade numérica (F3, `cos_sim > 0.9999`) foram fechadas sobre o pyannote; trocar exige nova bancada de EER e risco de regressão de qualidade de diarização. Custo técnico desproporcional a um risco LGPD que já é baixo.
- **Esforço:** alto (re-avaliação F3/F4 completa).

**Ranking de recomendação técnica:** **A > B > C > D.** A combina menor risco residual, reforço do pilar zero-cloud e custo razoável. C é aceitável se o líder decidir não tocar no empacotamento agora (o risco LGPD não obriga ação imediata). D só se justifica se houver outro motivo (ex.: o gate inviabilizar o build de forma recorrente).

---

## 5. DECISÃO DO LÍDER NECESSÁRIA (controlador de dados)

As decisões abaixo são do líder supremo (petrus), como controlador / dono do produto. NÃO devem ser tomadas pelo agente:

1. **Estratégia de distribuição do modelo** — escolher entre A (bundle offline), B (mirror nacional), C (manter HF documentado) ou D (trocar o modelo). Recomendação técnica do CISO: **A**.
2. **Base legal do produto quanto ao download** — ratificar que o download de artefato **não** é transferência internacional de dado pessoal (art. 33 não aplica), conforme já em `ropa.md:103` e fundamentado aqui. Confirmação final é do controlador + advogado humano (via Cláudio/CLO).
3. **Política de segredo de build (token HF)** — se mantiver fluxo que use token (opção C/D), ratificar a regra: token NUNCA no repo, sempre via env var / keystore; é responsabilidade do desenvolvedor, fora do tratamento de dado de paciente. Delegável ao `security-engineer`.
4. **Redistribuição (se A ou B)** — confirmar, via CLO/`compliance-legal`, a atribuição correta de licença ao redistribuir pyannote (MIT) e CAM++ (Apache-2.0) dentro do instalador. Já há base em `COMPLIANCE_LICENCAS.md`.

---

## 6. Recomendações de registro (não-decisórias, executáveis após decisão do líder)

- Manter `ropa.md:103` como está (art. 33 não aplica) — este parecer é a fundamentação.
- Se escolhida A/B, abrir item no `TODO.md` para empacotamento + atribuição de licença, sob CLO + `security-engineer`.
- Adicionar nota no `ripd_dpia.md` referenciando este parecer no tópico "transferência internacional / fornecimento de modelos" (hoje ausente lá).
- Higiene de segredo: garantir que `HUGGINGFACE_TOKEN` esteja em `.gitignore`/env e jamais em arquivo versionado (delegar verificação ao `security-engineer` / secret-scan do CI).

---

## 7. Mapa de delegação (você decide, a thread principal dispara)

| Necessidade | Agent operacional |
|---|---|
| Secret-scan do token HF, higiene de segredo no CI, gestão de `HUGGINGFACE_TOKEN` | `security-engineer` |
| Atribuição de licença na redistribuição (MIT/Apache), casar NOTICE/THIRD_PARTY | `compliance-legal` (com Cláudio/CLO) |
| Empacotamento bundle/mirror do `.onnx` (se opção A/B) | engenharia (via Caetano/CTO) |
