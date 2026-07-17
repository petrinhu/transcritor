# Parecer legal — stack pyannote/whisperX (transcritor)

**Data:** 2026-07-16 · **Autor:** compliance-legal (agente) · **Fontes:** fetched 2026-07-16 (página HF do community-1 + gate, ToS HF, Code of Conduct HF, repos CTranslate2/faster-whisper/whisperX, `whisperx/alignment.py`, páginas HF dos wav2vec2).

> **NÃO é aconselhamento jurídico vinculante.** Recomendação técnica de compliance. Ratificar com advogado humano antes do lançamento comercial (checklist ao final). Produto é software em saúde + comercial.

## Veredito executivo
**Redistribuir os pesos do `pyannote/speaker-diarization-community-1` embarcados no app, sem o usuário precisar de token HF = SIM, CONDICIONAL.** Licença = **CC-BY-4.0** (permite redistribuição comercial). O texto ATUAL do gate **não adiciona restrição de redistribuição** — é consentimento de contato/marketing da pyannoteAI. Cadeia de código toda permissiva (MIT/BSD/Apache), compatível com o AGPL-3.0 do projeto. Zero telemetria em runtime SE os pesos forem embarcados + modo offline forçado.

## Por pergunta
- **Q1 Redistribuição — GO condicional.** Gate verbatim: *"released under the CC-BY-4.0 license and will always remain freely accessible. By providing your details, you agree that we may email you occasionally..."* → é só consentimento de e-mail, sem "do not redistribute". CC-BY-4.0 §2(a)(1) = mundial, royalty-free, irrevogável, comercial ok. ToS HF ("Your Content"/"Intellectual Property") remete à licença do uploader (CC-BY-4.0), sem proibir re-hospedar. **Ressalvas:** (a) §2(a)(5)(C) "no downstream restrictions" → o EULA do app deve SEGREGAR código AGPL × pesos CC-BY (não impor termo sobre os pesos); (b) o texto do gate PODE mudar → **arquivar print datado do gate no momento do aceite** (a licença já concedida é irrevogável, §6(a)); (c) confirmar no download que o community-1 é self-contained (não puxa sub-modelos de outros repos em runtime, ao contrário do 3.1); (d) CC-BY-4.0 não tem patent grant — risco teórico baixo, item p/ advogado.
- **Q2 Uso comercial — GO.** CC-BY permite; ToS HF não proíbe; Code of Conduct é só comportamental (não trata de comercial/médico/redistribuição).
- **Q3 Cadeia de licenças — GO, zero copyleft novo:**
  | Componente | Licença | Copyleft | Compat. AGPL-3.0 |
  |---|---|---|---|
  | CTranslate2 | MIT | não | sim |
  | faster-whisper | MIT | não | sim |
  | whisperX | BSD-2 | não | sim |
  | wav2vec2 PT default `jonatasgrosman/wav2vec2-large-xlsr-53-portuguese` (em `whisperx/alignment.py`) | Apache-2.0, **não-gated** | não | sim |
  | base `facebook/wav2vec2-large-xlsr-53` | Apache-2.0, não-gated | não | sim |
  | pesos pyannote community-1 | CC-BY-4.0 | não | one-way OK (CC declara compat GPLv3) |
  Rodar SCA (syft/scancode) no requirements lock final antes do release.
- **Q4 Telemetria/LGPD — GO com enforcement OBRIGATÓRIO.** Inferência local NÃO envia áudio/texto do paciente a ninguém. MAS `huggingface_hub` faz chamadas de rede no CARREGAMENTO (etag/download on-first-use). Produto Zero-Cloud: **embarcar pesos + carregar por path local + `HF_HUB_OFFLINE=1` + `TRANSFORMERS_OFFLINE=1`** → zero chamadas. Evidência: teste automatizado sem rede provando ausência de egress (artefato de conformidade, como ID-299).
- **Q5 Atribuição CC-BY-4.0 (§3(a)):** no pacote + tela "Sobre → Licenças de terceiros": (1) criador (pyannote/pyannoteAI) + copyright; (2) "CC BY 4.0" + link; (3) link ao original (página HF); (4) indicar modificações se quantizar/converter; (5) remover se o licenciante pedir. `THIRD-PARTY-LICENSES`/NOTICE no pacote (reusar infra do ID-298). Citar papers = cortesia.
- **Q6 Spike interno — GO sem ressalva material.** Dev baixa com token próprio, aceita o gate (só e-mail marketing, opt-out), avalia interno. Disciplina: não redistribuir os pesos fora do time até o advogado ratificar; guardar o print do gate já no spike.

## Checklist p/ o advogado humano (pré-lançamento comercial)
1. Ratificar a leitura do gate (com print datado) = sem termo restringindo redistribuição.
2. Ausência de patent grant na CC-BY-4.0 — aceitável p/ produto médico comercial?
3. EULA: segregação código AGPL-3.0 × pesos CC-BY-4.0 × libs MIT/BSD/Apache (sem downstream restrictions §2(a)(5)(C)).
4. AGPL §13 (rede) — inerte no offline; reconfirmar se surgir modo servidor (ID-297).
5. **Enquadramento regulatório do app como software em saúde (ANVISA/SaMD)** — fora do escopo de licenças, mas OBRIGATÓRIO antes do go-to-market médico.
6. Confirmar que quantização/conversão dos pesos é "Adapted Material" e a atribuição de modificação basta.
