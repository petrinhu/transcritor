# ADR-0001: Portas de runtime QObject (com sinais) vs. interfaces puras ISP

- **Status:** Aceito
- **Data:** 2026-05-27
- **Decisores:** Petrus (criador do projeto)
- **Contexto técnico:** ID-155 (IDownloadModelos), ID-158 (IFoundation)

## Contexto

A camada Foundation expõe portas (ports) consumidas pelas camadas externas
(Frontend, Middleware). Há duas naturezas distintas de porta:

1. **Portas de valor/serviço síncronas** — request/response puro, sem notificação
   assíncrona (ex.: `IRepositorioSessao`, `IAliasMapCache`, `IEngineFactory`,
   `IGerenciadorModelos`, `ICriptografia`, `IGerenciadorDicionario`).
2. **Portas de runtime que NOTIFICAM o consumidor** de forma assíncrona — precisam
   emitir **sinais Qt** para a UI reagir a eventos do pipeline (ex.:
   `IDownloadModelos`: progresso/conclusão/erro; `IFoundation`: `novaTranscricao`,
   `falanteAtivoAlterado`, `sessaoCarregada`).

Restrições do Qt:
- O Qt **proíbe herança múltipla de QObject**. Uma porta que declara `signals:` é
  obrigatoriamente um QObject; o concreto que a implementa não pode herdar QObject
  duas vezes.
- `Q_OBJECT` em header puro (sem TU) não tem onde o `moc`/vtable serem emitidos →
  o link falha (`undefined reference to vtable / staticMetaObject`).

## Decisão

1. **Porta com sinais = QObject abstrato.** `class IX : public QObject { Q_OBJECT
   public: explicit IX(QObject* parent=nullptr); ~IX() override; ... = 0;
   signals: ... };`. O concreto herda de `IX` (**não** de `QObject`).
2. **`.cpp` âncora obrigatório.** Cada porta QObject tem um `src/foundation/IX.cpp`
   com o destrutor out-of-line `IX::~IX() = default;`. O destrutor out-of-line é a
   *key function*: emite a vtable e dá ao AUTOMOC a TU onde compilar o `moc`.
   Registrar o `.cpp` em `SOURCES` e o header em `HEADERS` no CMakeLists.
3. **Porta sem sinais = interface C++ pura.** Sem QObject, sem `Q_OBJECT`. Mantém o
   limite ISP (≤5 métodos por interface coesa).
4. **Critério de escolha:** o contrato precisa *empurrar* notificações
   (push/observer)? → porta QObject. É só *pull* síncrono? → interface pura.

## Consequências

**Positivas:** mockabilidade da UI (conecta sinais via ponteiro de porta, recebe
stub QObject em teste); padrão único documentado; ISP preservado nas portas
síncronas.

**Custo aceito:** cada porta QObject carrega um `.cpp` âncora (1 linha); sinais
contam como superfície e devem ser auditados à parte da contagem ISP; acoplamento
ao runtime Qt/moc (aceitável — projeto é Qt-native).

**Risco:** esquecer o `.cpp` âncora gera erro de link obscuro ("undefined vtable").
Mitigado por este ADR + checklist de revisão. Herança dupla acidental de QObject
falha na compilação (falha cedo).

## Alternativas consideradas

1. **Interface pura + objeto sinalizador (signal bus) separado.** Rejeitada: dobra
   a superfície, mais cerimônia, sem ganho num app Qt-native.
2. **`std::function` callbacks no lugar de sinais.** Rejeitada: perde
   thread-affinity/`QueuedConnection` (crítico — `novaTranscricao` é emitido de
   thread secundária via QtConcurrent), perde introspecção do moc usada em testes.
3. **Manter o concreto sem porta (status quo).** Rejeitada: impede mock, viola DIP
   no Frontend — é o problema que ID-155/ID-158 corrigem.

## Reversibilidade

Two-way door. É convenção de modelagem de portas; trocar afeta os headers de porta,
não o domínio nem a persistência. Custo proporcional ao número de portas QObject
(hoje 2: `IDownloadModelos`, `IFoundation`).
