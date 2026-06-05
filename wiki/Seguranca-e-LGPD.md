# Segurança e LGPD

> **Tipo:** Explicação · **Público:** desenvolvedores, integradores, controladores de dados

Esta página resume o **modelo de segurança técnico** do Transcritor Médico e como ele
se relaciona com a **LGPD**. A documentação jurídica completa está em
[`docs/legal/`](../src/branch/main/docs/legal).

> **Aviso importante.** Os controles abaixo descrevem o que o software faz
> **tecnicamente**. Isso **não constitui, por si só, declaração de conformidade com a
> LGPD**. A conformidade depende também de medidas organizacionais sob
> responsabilidade do controlador (médico/clínica). Os documentos em `docs/legal/`
> são orientação técnica para alinhamento com advogado e **não substituem
> aconselhamento jurídico**.

[← Voltar ao Home](Home)

---

## Modelo de criptografia

Todo dado médico é cifrado em repouso. O esquema usa chaves em camadas (envelope
encryption):

```mermaid
flowchart LR
    KS["Keystore do SO\n(Secret Service / KWallet\nvia QtKeychain)"] -->|chave-mestra de 256 bits| ARGON["Argon2id (KDF)"]
    ARGON -->|KEK| WRAP["AES-256-GCM"]
    RAND["RAND_bytes(32)"] -->|DEK por sessão| WRAP
    WRAP -->|DEK cifrada| DB[("SQLite WAL cifrado")]
    DEK2["DEK"] -->|AES-256-GCM por segmento| DB
    HKDF["HKDF\n(expansão de material aleatório)"] -.-> WRAP
```

> Esquema de chaves: a chave-mestra vem do keystore do SO, alimenta o Argon2id que
> deriva a KEK; a KEK cifra a DEK de cada sessão; a DEK cifra os segmentos com
> AES-256-GCM. Nenhuma chave fica em texto claro no disco.

### Componentes

| Mecanismo | Papel | Onde |
|---|---|---|
| **AES-256-GCM** | Cifragem autenticada de cada segmento e da DEK de sessão. | Backend (cripto). |
| **Argon2id** | KDF memory-hard para derivar a KEK a partir da chave-mestra (defesa de senha humana). | Backend. |
| **HKDF** | Expansão de material aleatório (não substitui Argon2id; uso correto por tipo de entrada). | Backend. |
| **RAND_bytes** | Geração de DEKs aleatórias por sessão. | Backend. |
| **QtKeychain** | Guarda a chave-mestra no keystore do SO (Secret Service / KWallet), fora do disco em claro. | Backend (ADR-0002). |
| **OPENSSL_cleanse** | Zera buffers sensíveis na memória após o uso. | Transversal. |
| **SQLite WAL + `secure_delete=ON`** | Persistência crash-safe; expurgo seguro (zera páginas liberadas) + `VACUUM`. | Backend. |

> **Regra de ouro (CONTRACT §8.3):** Argon2id = senhas humanas; HKDF = expandir
> material aleatório; RAND_bytes = gerar DEKs. **Nunca** SHA-256 direto como KDF.

### Por que a chave-mestra vai para o keystore

Guardar a chave de 256 bits ao lado do dado (em `QSettings`/arquivo `.conf`) tornaria
o Argon2id/AES um teatro: quem lê o arquivo deriva tudo. Mover a chave para o keystore
do SO **descorrelaciona chave e dado** - mesmo que um `.db` vaze (sync de nuvem,
backup acidental), falta a chave. Decisão e *threat model* em
[`docs/adr/0002-chave-mestra-no-keystore-do-so.md`](../src/branch/main/docs/adr/0002-chave-mestra-no-keystore-do-so.md).

> **Pré-requisito documentado:** LUKS (disco cifrado) continua sendo recomendação de
> base. O keystore mitiga o vetor de vazamento de arquivo, não substitui a cifragem
> de disco contra acesso físico.

---

## Proteções de privacidade adicionais

- **Anonimização em logs:** o `AnonimizadorLGPD` é injetado no `Logger`; a PII é
  anonimizada **antes** de ir para o arquivo e para o stderr (capturado pelo
  journald).
- **Clipboard sem vazamento:** a injeção de texto via clipboard marca o conteúdo com
  `x-kde-passwordManagerHint=secret` (klipper não arquiva) e restaura o clipboard
  após o paste, removendo a PII da área de transferência.
- **Expurgo seguro:** eliminação de sessão usa wipe criptográfico real
  (`secure_delete=ON` + `VACUUM` + FK `ON DELETE CASCADE`), não DELETE lógico.
- **Avisos de exportação/clipboard:** export e cópia de texto clínico disparam aviso
  (fail-secure), pois saem do cofre cifrado em claro.

---

## Conformidade LGPD (orientação técnica)

O app trata, em larga medida, **dados pessoais sensíveis** (saúde e biometria),
regidos pelo **art. 11** da LGPD. Pontos centrais:

- **Papéis:** o médico/clínica é o **controlador**. O fornecedor do software, por ser
  zero-cloud (não acessa dado), tende a não ser operador - a confirmar com advogado.
- **Base legal:** para o conteúdo clínico (voz/texto do paciente), a base proposta é
  o **art. 11, II, "f"** (tutela da saúde); para a **biometria de voz do médico**
  (DoctorLock), **art. 11, II, "a"** (consentimento) e/ou segurança do operador.
- **Retenção:** concilia o dever de guarda de prontuário do CFM (≈20 anos) com a
  minimização da LGPD. Dado clínico segue o prazo regulatório; dados auxiliares
  (áudio bruto, biometria, logs) têm prazo curto.
- **Direitos do titular (art. 18):** acesso, correção, eliminação (com a ressalva da
  guarda obrigatória), portabilidade (export `.json`), informação sobre
  compartilhamento (nenhum - zero-cloud).

### Documentos legais (fonte da verdade)

| Documento | Conteúdo |
|---|---|
| [`base_legal.md`](../src/branch/main/docs/legal/base_legal.md) | Base legal por operação de tratamento. |
| [`ropa.md`](../src/branch/main/docs/legal/ropa.md) | Registro das Atividades de Tratamento (art. 37). |
| [`ripd_dpia.md`](../src/branch/main/docs/legal/ripd_dpia.md) | Relatório de Impacto à Proteção de Dados (RIPD/DPIA). |
| [`consentimento.md`](../src/branch/main/docs/legal/consentimento.md) | Aviso e termo de consentimento. |
| [`politica_retencao.md`](../src/branch/main/docs/legal/politica_retencao.md) | Retenção e expurgo (CFM × LGPD). |
| [`breach_runbook.md`](../src/branch/main/docs/legal/breach_runbook.md) | Direitos do titular + runbook de resposta a incidente. |

> Todos os documentos legais trazem **avisos jurídicos** e **placeholders `[...]`** a
> serem preenchidos e validados por advogado/DPO antes de uso em produção com dado
> real de paciente.

---

## Auditoria de segurança

As auditorias internas estão em
[`docs/auditoria/`](../src/branch/main/docs/auditoria) (varredura de segredos,
portas de rede, SQL, DBus, permissões de arquivo, CVE/SBOM). O relatório consolidado
[`A10_relatorio_final.md`](../src/branch/main/docs/auditoria/A10_relatorio_final.md)
mantém o gate de release **NO-GO** enquanto houver pendência crítica de segurança e
dívida documental LGPD. Trate o produto como pré-1.0.

---

[← Voltar ao Home](Home) · Próximo: [Motores STT](Motores-STT)

---

*Revisão: 2026-06-04 · Owner: technical-writer · Deriva de `docs/ARCHITECTURE.md`, `docs/adr/0002`, `docs/legal/*` e `settings_keys.hpp`.*
