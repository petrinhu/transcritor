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
