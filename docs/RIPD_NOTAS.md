# RIPD — Notas técnicas de apoio

Documento de apoio ao **RIPD** (Relatório de Impacto à Proteção de Dados Pessoais)
formal do projeto Transcritor Médico (consolidação prevista em W9 / ID-217).

Registra decisões técnicas que afetam a proteção de dados pessoais e que precisam
ser refletidas no RIPD formal. Não substitui o RIPD — alimenta-o.

---

## Dados em texto claro (decisão técnica)

Itens onde, por restrição técnica justificada, um dado **não** é cifrado em repouso.
Cada item traz o motivo, o risco residual e a mitigação adotada.

### Coluna `sessoes.data` (timestamp)

- **Tipo:** Metadado técnico (timestamp ISO8601, `Qt::ISODate`)
- **Motivo em claro:** necessário para expurgo automático por retenção (LGPD art. 16).
  A query de expurgo (ID-47, `expurgarSessoesAntigas`) aplica a função SQL
  `datetime(data)` sobre a coluna no próprio SQLite
  (`WHERE datetime(data) < datetime('now','localtime', ?)`). Um valor cifrado (BLOB
  binário opaco) faria `datetime()` retornar `NULL`, e `NULL < ...` é sempre falso
  no SQLite — **nenhuma** sessão seria elegível ao expurgo. Resultado: degradação
  silenciosa de uma garantia de compliance.
- **Risco:** correlação temporal de consultas (baixo — sem identificador de paciente
  na coluna; `data` é apenas o instante da sessão).
- **Mitigação:** expurgo configurável via ID-47 (`SK::kRetencaoDias`); o próprio
  mecanismo que exige a coluna em claro também limita a janela de exposição.
- **Aceito:** sim — documentado aqui para o RIPD formal (W9 / ID-217). Ref. ID-174, ID-228.

### Dicionário médico (`medicamentos.json` / `siglas.json`)

- **Tipo:** Base de conhecimento genérica (vocabulário clínico/farmacológico universal).
  `siglas.json` = `chave → significado` (ex. `AAS → Ácido Acetilsalicílico`);
  `medicamentos.json` = `substância → {marcas, variações fonéticas}` (ex. `fluoxetina`).
- **Motivo em claro:** o conteúdo é, por contrato, **não pessoal** — termos médicos
  genéricos usados para correção/expansão da transcrição (`SanitizadorMedico` e correção
  fonética). Não é dado de paciente, logo não há base para tratá-lo como dado sensível
  de saúde individual (LGPD art. 11). A cifra em repouso desses arquivos é o escopo do
  **ID-39** (CRUD de dicionário criptografado, pendente) — não do ID-227.
- **Risco:** o canal de inserção é texto livre (`adicionarSigla`/`adicionarMedicamento`,
  acionado por `QInputDialog` na UI). Um operador poderia, por engano, digitar um
  identificador pessoal (CPF, RG, CNS, e-mail), transformando uma base genérica em
  repositório de PII em claro.
- **Mitigação:** **contrato LGPD explícito** documentado em cada método de adição +
  **guarda fail-fast** (`pareceIdentificadorPessoal`) que rejeita (retorna `false`)
  termos com padrão de CPF/RG/CNS/e-mail antes de qualquer escrita. Os termos genéricos
  legítimos (ex. `amoxicilina`, `PA`) passam normalmente.
- **Aceito:** sim — não cifrado por ora (ID-227); cifra plena fica para o ID-39.
  Documentado aqui para o RIPD formal (W9 / ID-217). Ref. ID-227, ID-39.
