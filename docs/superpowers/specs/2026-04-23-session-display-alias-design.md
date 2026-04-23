# Design Spec — IDs 27-28-29: Session Display & Speaker Alias Management

**Data:** 2026-04-23
**Autor:** Petrus Silva Costa
**Status:** Aprovado — aguardando implementação

---

## 1. Contexto e Motivação

Três IDs complementares que fecham o ciclo de exibição, identidade de falante e persistência:

- **ID-27:** Carregar sessão salva com segmentos e aliases reconstituídos no editor
- **ID-28:** Renderização rich-text — timestamp cinza, nome do falante em bold+cor, texto normal
- **ID-29:** Renomear falante em `ListaFalantes` com rebind retroativo de todos os segmentos exibidos

O estado atual mostra transcrições como texto plano sem identidade visual, sem forma de carregar sessões anteriores no editor, e sem modo de renomear "PACIENTE 1" para "João da Silva" em tempo real.

---

## 2. Decisões de Design Aprovadas

| Questão | Escolha |
|---|---|
| Display de segmentos | Color por falante (timestamp cinza, nome bold+cor, texto normal) |
| Rename UI | Inline edit + ícone ✎ (hover → ícone aparece; clique ou dblclick edita) |
| Rebind retroativo | Data model (`QVector<SegmentoTranscricao>` no Impl) + re-render completo |
| Fonte da cor | `ListaFalantes::corDoFalante(falanteId)` — paleta hardcoded de 6 cores |
| Trigger de carregamento | Click em `listaHistorico` (sidebar existente) |
| Export/clipboard | `IFormatador` recebe `(QVector<SegmentoTranscricao>, QMap aliases)` |

---

## 3. Arquitetura

### 3.1 Extensão de Port: `IRepositorioSegmentos`

```cpp
// include/foundation/IRepositorioSegmentos.hpp — 2 → 3 métodos (ISP ≤5 ok)
virtual QVector<SegmentoTranscricao> carregarSegmentos(int sessaoId) = 0;
// Retorna vetor vazio em caso de falha (sessão inválida, DEK ausente)
```

`GerenciadorBanco` implementa: descriptografa texto com DEK da sessão via AES-256-GCM.

### 3.2 Foundation — novos públicos

```cpp
// include/foundation/foundation.hpp
// setters injetados por JanelaPrincipal pós-construção (raw non-owning, GerenciadorBanco impl ambos)
void setRepositorioSegmentos(IRepositorioSegmentos* repo);
void setAliasCache(IAliasMapCache* cache);
void carregarSessao(int sessaoId);

// signals:
void sessaoCarregada(QVector<SegmentoTranscricao> segmentos,
                     QMap<QString,QString>          aliases);
```

`Foundation::Impl` ganha:
```cpp
IRepositorioSegmentos* repositorioSegmentos_ = nullptr;
IAliasMapCache*        aliasCache_           = nullptr;
```

Sequência de `carregarSessao(id)`:
1. `repositorio_->carregarSessao(id)` — abre contexto DB da sessão
2. `repositorioSegmentos_->carregarSegmentos(id)` — carrega segmentos decriptados
3. `aliasCache_->buscarMapa(id)` — carrega aliases (LRU → DB fallback)
4. Emite `sessaoCarregada(segmentos, aliases)` na thread principal

Se `repositorioSegmentos_ == nullptr`: emite `sessaoCarregada({}, {})` + `qWarning`.

### 3.3 `IFormatador` — assinatura atualizada

```cpp
// include/utils/iformatador.hpp — remove struct Segmento interno
virtual QString formatar(const QVector<SegmentoTranscricao>& segs,
                          const QMap<QString,QString>&         aliases,
                          const QString& titulo = {}) const = 0;
```

Todos os 5 formatadores (`txt`, `md`, `srt`, `json`, `pdf`) são atualizados. Cada um resolve `aliases.value(seg.falante_id, seg.falante_id)` internamente para obter o nome de exibição.

### 3.4 `JanelaPrincipal::Impl` — novos membros

```cpp
QVector<SegmentoTranscricao> segmentosExibidos_;   // data model
QMap<QString,QString>        aliasesAtuais_;        // espelho do cache
AliasMapLRUCache*            aliasCache_;           // non-owning
int                          sessaoAtualId_ = -1;
```

Novo método privado: `void _renderizarEditor();`
Novos slots: `onSessaoCarregada(...)`, `onFalanteRenomeado(...)`, `onHistoricoItemClicado(...)`.

### 3.5 `ListaFalantes` — mudanças de API

```cpp
// Separação falanteId (ID de diarização) de displayName (alias)
void adicionarFalante(const QString& falanteId,
                       const QString& displayName,
                       const QColor&  cor);           // 2 args → 3 args
void renomearFalante(const QString& falanteId, const QString& novoDisplayName);
QColor corDoFalante(const QString& falanteId) const;

// Signal novo:
void falanteRenomeado(const QString& falanteId, const QString& novoNome);
```

`QMap<QString,QColor> cores_` permanece; passa a ser indexado por `falanteId` (ex: "MEDICO", "PACIENTE 1").

**Paleta hardcoded (6 cores):**
- Médico: `Qt::blue`
- Pacientes: verde (`#5cd674`), laranja (`#d4a44a`), roxo (`#a44ad4`), amarelo (`#d4d44a`), rosa (`#d44a9e`)
- Round-robin se > 6 falantes

**Mudanças adicionais em `ListaFalantes`:**
- `falanteId` armazenado em `QListWidgetItem::setData(Qt::UserRole, falanteId)` para permitir busca por ID em `setFalanteAtivo` e `renomearFalante`
- `limpar()` apenas limpa sem re-adicionar "médico" (speakers adicionados por JanelaPrincipal)
- Construtor: remove `adicionarFalante("médico", Qt::blue)` hardcoded
- `setFalanteAtivo(falanteId)` passa a buscar pelo `Qt::UserRole`, não pelo texto exibido

**Speaker addition em sessão ativa:**
`onNovaTranscricao(seg)` verifica se `seg.falante_id` já está na lista; se não, chama `adicionarFalante(seg.falante_id, aliasesAtuais_.value(seg.falante_id, seg.falante_id), paleta[índice])` antes do append ao editor.

---

## 4. Data Flow

### 4.1 Sessão nova (ID-28) — append incremental

```
Foundation::novaTranscricao(seg)
  → onNovaTranscricao(seg)
      segmentosExibidos_.append(seg)
      displayName = aliasesAtuais_.value(seg.falante_id, seg.falante_id)
      cor         = listaFalantes_->corDoFalante(seg.falante_id)
      QTextCursor::insertText(...)   // append, sem re-render completo
```

### 4.2 Carregar sessão (ID-27) — rebuild completo

```
listaHistorico_->itemClicked
  → se estaAtiva(): QMessageBox::warning → retorna
  → se segmentosExibidos_ não vazio: QMessageBox::Yes/No "Descartar alterações?"
      No → retorna
  → foundation_->carregarSessao(id)
  → onSessaoCarregada(segs, aliases)
      aliasesAtuais_     = aliases
      segmentosExibidos_ = segs
      sessaoAtualId_     = id
      listaFalantes_->limpar()
      // para cada falanteId único em segs:
      //   cor = paleta[índice % 6]
      //   listaFalantes_->adicionarFalante(falanteId, aliases.value(falanteId, falanteId), cor)
      _renderizarEditor()
```

### 4.3 Rename + rebind (ID-29)

```
Usuário edita inline em ListaFalantes → Enter
  → validação: nome não vazio/só espaços
  → emit falanteRenomeado(falanteId, novoNome)
  → onFalanteRenomeado(falanteId, novoNome)
      aliasesAtuais_[falanteId] = novoNome
      if (sessaoAtualId_ >= 0)
          aliasCache_->escreverAlias(sessaoAtualId_, falanteId, novoNome)  // void
      _renderizarEditor()
```

### 4.4 `_renderizarEditor()` — implementação

```cpp
editor_->setUpdatesEnabled(false);
editor_->clear();
QTextCursor cursor(editor_->document());
for (const auto& seg : segmentosExibidos_) {
    QString displayName = aliasesAtuais_.value(seg.falante_id, seg.falante_id);
    QColor  cor         = listaFalantes_->corDoFalante(seg.falante_id);
    // QTextCharFormat para timestamp (cinza), nome (bold+cor), texto (normal)
}
editor_->setUpdatesEnabled(true);
// setUpdatesEnabled(false/true) elimina flicker no rebuild de até 500 segmentos
```

### 4.5 Export / clipboard

JanelaPrincipal chama `formatador->formatar(segmentosExibidos_, aliasesAtuais_, titulo)`.
`IFormatador::formatar` (txt) produz: `[ddmmyyyy - hh:mm:ss.d - utc+x] - [nome resolvido]: texto`.

### 4.6 Wiring em JanelaPrincipal

```cpp
// pós-construção:
foundation_->setAliasCache(aliasCache_);

connect(foundation_.get(), &Foundation::sessaoCarregada,
        this, &JanelaPrincipal::onSessaoCarregada);
connect(listaFalantes_, &ListaFalantes::falanteRenomeado,
        this, &JanelaPrincipal::onFalanteRenomeado);
connect(listaHistorico_, &QListWidget::itemClicked,
        this, &JanelaPrincipal::onHistoricoItemClicado);
```

---

## 5. Error Handling & Edge Cases

### Carregar sessão

| Situação | Comportamento |
|---|---|
| `sessaoAtualId_` == id pedido | No-op — sessão já ativa |
| `carregarSegmentos` retorna `{}` | `sessaoCarregada` emite listas vazias; editor limpa; `qWarning` |
| `aliasCache_ == nullptr` | `buscarMapa` não chamado; aliases = `{}`; segmentos exibem `falante_id` bruto |
| Gravação ativa (`estaAtiva()`) | `QMessageBox::warning` "Pare a gravação antes de carregar"; operação cancelada |
| Sessão sem aliases (banco legado) | `buscarMapa` retorna `{}` → exibe `falante_id` bruto; funcional |

### Rename

| Situação | Comportamento |
|---|---|
| Nome vazio ou só espaços | `renomearFalante` restaura texto anterior; sinal não emitido |
| Esc durante edição inline | Texto restaurado; sinal não emitido |
| `sessaoAtualId_ == -1` | `escreverAlias` não chamado; alias fica apenas em `aliasesAtuais_` |
| Write-through falha (DB) | `escreverAlias` é `void`; falha logada internamente por `AliasMapLRUCache` |

### Renderização

| Situação | Comportamento |
|---|---|
| > 6 falantes | `corDoFalante` usa `índice % 6` sobre paleta fixa |
| `segmentosExibidos_` vazio | `editor_->clear()` apenas; sem iteração |
| `falanteId` desconhecido em `corDoFalante` | Retorna `Qt::gray`; falante adicionado com cor padrão |

---

## 6. LGPD

`aliasesAtuais_` e `segmentosExibidos_` contêm PII em RAM. Ao fechar sessão ou carregar outra:

```cpp
// zeroing antes de limpar — conforme regra LGPD do projeto
for (auto& v : aliasesAtuais_)     v.fill(QChar(0));
for (auto& seg : segmentosExibidos_) seg.texto.fill(QChar(0));
aliasesAtuais_.clear();
segmentosExibidos_.clear();
```

---

## 7. Testing

### Fakes necessários

```cpp
// FakeRepositorioSegmentos (novo, em tests/)
QVector<SegmentoTranscricao> carregarSegmentos(int) override {
    return { {1000, "MEDICO", "Olá", 0.95f}, {2000, "PACIENTE 1", "Bom dia", 0.90f} };
}

// FakeAliasCache (reusar/adaptar FakeRepositorioAlias de test_alias_map_lru_cache.cpp)
```

### Testes de Foundation (`test_foundation.cpp`)

| Teste | Verifica |
|---|---|
| `tdd_carregarSessaoEmiteSessaoCarregada` | Sinal emitido com segs + aliases do fake |
| `tdd_carregarSessaoSemAliasCache` | `aliasCache_ == nullptr` → aliases `{}`, sem crash |
| `tdd_carregarSessaoRepositorioVazio` | Fake retorna `{}` → sinal emitido com vetores vazios |

### Testes de ListaFalantes (`tests/test_lista_falantes.cpp` — novo)

| Teste | Verifica |
|---|---|
| `tdd_adicionarFalanteComDisplayName` | Nome exibido = displayName; cor indexada por falanteId |
| `tdd_corDoFalanteRetornaCorCorreta` | `corDoFalante("MEDICO")` == `Qt::blue` |
| `tdd_corDoFalanteDesconhecidoRetornaGray` | falanteId não cadastrado → `Qt::gray` |
| `tdd_renomearFalanteEmiteSinal` | Enter → `falanteRenomeado("PACIENTE 1", "João")` emitido |
| `tdd_renomearFalanteVazioNaoEmite` | Nome vazio → sinal não emitido, texto restaurado |
| `tdd_escCancelaEdicao` | Esc → sinal não emitido, texto restaurado |
| `tdd_roundRobinAcimaDe6Falantes` | 7º falante recebe cor[0] da paleta |

### Testes de IFormatador (`test_formatador_txt.cpp` — adaptar)

| Teste | Verifica |
|---|---|
| `tdd_formatadorTxtResolveAlias` | `aliases["PACIENTE 1"] = "João"` → linha contém `[João]:` |
| `tdd_formatadorTxtFallbackSemAlias` | `aliases` vazio → linha contém `[PACIENTE 1]:` |

---

## 8. Arquivos Criados / Modificados

| Ação | Arquivo |
|---|---|
| Modificar | `include/foundation/IRepositorioSegmentos.hpp` — adicionar `carregarSegmentos` |
| Modificar | `include/foundation/foundation.hpp` — `setRepositorioSegmentos`, `setAliasCache`, `carregarSessao`, `sessaoCarregada` |
| Modificar | `src/foundation/foundation.cpp` — implementar novos métodos |
| Modificar | `include/utils/iformatador.hpp` — nova assinatura de `formatar` |
| Modificar | `src/utils/formatador_txt.cpp` (e md, srt, json, pdf) — nova assinatura |
| Modificar | `include/frontend/lista_falantes.hpp` — nova API |
| Modificar | `src/frontend/lista_falantes.cpp` — implementar falanteId/displayName, ícone ✎ |
| Modificar | `src/frontend/janela_principal.cpp` — data model, wiring, `_renderizarEditor` |
| Modificar | `src/backend/gerenciador_banco.cpp` — implementar `carregarSegmentos` |
| Criar | `tests/test_lista_falantes.cpp` — 7 novos testes TDD |
| Modificar | `tests/test_frontend.cpp` — atualizar `adicionarFalante` de 2 para 3 args |
| Modificar | `tests/test_foundation.cpp` — 3 novos testes |
| Modificar | `tests/test_formatador_txt.cpp` — 2 testes adaptados |
