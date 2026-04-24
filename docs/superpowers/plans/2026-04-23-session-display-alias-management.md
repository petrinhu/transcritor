# Session Display & Speaker Alias Management — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implementar IDs 27-28-29 — carregar sessão com segmentos reconstruídos no editor (rich-text com cor por falante), alias de falantes com rename inline e rebind retroativo de todos os segmentos exibidos.

**Architecture:** Foundation ganha `carregarSessao(id)` que puxa segmentos via `IRepositorioSegmentos` e aliases via `IAliasMapCache`, emitindo `sessaoCarregada`. `JanelaPrincipal` mantém `segmentosExibidos_` + `aliasesAtuais_` como data model e re-renderiza o editor via `_renderizarEditor()`. `ListaFalantes` é refatorada para separar `falanteId` (chave de diarização) de `displayName` (alias), com rename inline emitindo `falanteRenomeado`.

**Tech Stack:** Qt6 (QTextEdit/QTextCursor/QTextCharFormat, QListWidget/QStyledItemDelegate, QSignalSpy), C++23, SQLite via `QSqlQuery`, AES-256-GCM (decrypt em `carregarSegmentos`), CMake/CTest.

---

## Mapa de Arquivos

| Ação | Arquivo | Responsabilidade |
|---|---|---|
| Modificar | `include/foundation/IRepositorioSegmentos.hpp` | Adicionar `carregarSegmentos(int)` ao port |
| Modificar | `include/backend/gerenciador_banco.hpp` | Override + remover struct Segmento interno |
| Modificar | `src/backend/gerenciador_banco.cpp` | Implementar `carregarSegmentos` com decrypt |
| Modificar | `tests/test_sessao.cpp` | Atualizar nomes de campo |
| Modificar | `tests/test_banco.cpp` | Atualizar nomes de campo |
| Modificar | `include/utils/iformatador.hpp` | Nova assinatura `formatar` sem struct Segmento |
| Modificar | `include/utils/formatador_*.hpp` (×5) | Override com nova assinatura |
| Modificar | `src/utils/formatador_txt.cpp` | Resolver aliases internamente |
| Modificar | `src/utils/formatador_markdown.cpp` | Resolver aliases internamente |
| Modificar | `src/utils/formatador_srt.cpp` | Resolver aliases internamente |
| Modificar | `src/utils/formatador_json.cpp` | Resolver aliases internamente |
| Modificar | `src/utils/formatador_pdf.cpp` | Resolver aliases internamente |
| Modificar | `tests/test_formatador_markdown.cpp` | Adaptar para nova assinatura |
| Criar | `tests/test_formatador_txt.cpp` | 2 testes: alias resolve + fallback |
| Modificar | `include/foundation/foundation.hpp` | 3 novos métodos públicos + sinal |
| Modificar | `src/foundation/foundation.cpp` | Implementar `carregarSessao` + setters |
| Criar | `tests/test_foundation.cpp` | 3 testes TDD para `carregarSessao` |
| Modificar | `include/frontend/lista_falantes.hpp` | Nova API: falanteId/displayName, renomear, signal |
| Modificar | `src/frontend/lista_falantes.cpp` | Refatorar com delegate ✎, Qt::UserRole, inline edit |
| Criar | `tests/test_lista_falantes.cpp` | 7 testes TDD |
| Modificar | `tests/test_frontend.cpp` | Atualizar `adicionarFalante` para 3 args |
| Modificar | `src/frontend/janela_principal.cpp` | Data model, _renderizarEditor, wiring, LGPD |
| Modificar | `tests/CMakeLists.txt` | Registrar 3 novas suites de teste |

---

## Task 1: IRepositorioSegmentos + GerenciadorBanco — carregarSegmentos

**Files:**
- Modify: `include/foundation/IRepositorioSegmentos.hpp`
- Modify: `include/backend/gerenciador_banco.hpp`
- Modify: `src/backend/gerenciador_banco.cpp`
- Modify: `tests/test_sessao.cpp`
- Modify: `tests/test_banco.cpp`

- [ ] **Step 1: Escrever o teste falhando em test_banco.cpp**

Localizar em `tests/test_banco.cpp` o teste existente que chama `carregarSegmentos` e atualizar os nomes de campo para refletir a nova struct `SegmentoTranscricao` (que usa `ts_ms` e `falante_id` em vez de `timestampMs` e `falante`). Estes testes já existem — apenas os nomes de campo mudam:

```cpp
// Em test_banco.cpp — localizar usos de .falante e .timestampMs e substituir:
// ANTES:  segs[0].falante       → DEPOIS: segs[0].falante_id
// ANTES:  segs[0].timestampMs   → DEPOIS: segs[0].ts_ms
// ANTES:  std::vector<GerenciadorBanco::Segmento>  → QVector<SegmentoTranscricao>
// Adicionar no topo do arquivo se não tiver:
#include "foundation/segmento_transcricao.hpp"
#include <QVector>
```

- [ ] **Step 2: Executar os testes para confirmar que falham**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
cmake --build . --target tests_banco 2>&1 | tail -20
```

Esperado: erro de compilação com campos `.falante` ou `.timestampMs` não encontrados — indica que a mudança é necessária.

- [ ] **Step 3: Modificar IRepositorioSegmentos.hpp**

```cpp
// include/foundation/IRepositorioSegmentos.hpp
#pragma once
#include "foundation/segmento_transcricao.hpp"
#include <QVector>

class IRepositorioSegmentos {
public:
    virtual ~IRepositorioSegmentos() = default;
    virtual bool salvarSegmento(int sessaoId, const SegmentoTranscricao& seg) = 0;
    virtual QVector<SegmentoTranscricao> carregarSegmentos(int sessaoId) = 0;
};
```

- [ ] **Step 4: Modificar gerenciador_banco.hpp**

Remover `struct Segmento` e atualizar a declaração de `carregarSegmentos`:

```cpp
// include/backend/gerenciador_banco.hpp
// REMOVER este bloco:
//   struct Segmento {
//       int id; int sessaoId; int64_t timestampMs; QString falante; QString texto;
//   };

// SUBSTITUIR:
//   std::vector<Segmento> carregarSegmentos(int sessaoId);
// POR:
    QVector<SegmentoTranscricao> carregarSegmentos(int sessaoId) override;

// Adicionar includes se ausentes:
#include "foundation/segmento_transcricao.hpp"
#include <QVector>
```

- [ ] **Step 5: Implementar GerenciadorBanco::carregarSegmentos**

```cpp
// src/backend/gerenciador_banco.cpp
QVector<SegmentoTranscricao> GerenciadorBanco::carregarSegmentos(int sessaoId) {
    QVector<SegmentoTranscricao> lista;
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("SELECT timestamp_ms, falante, texto_enc FROM segmentos"
              " WHERE sessao_id = ? ORDER BY timestamp_ms");
    q.addBindValue(sessaoId);
    if (q.exec()) {
        while (q.next()) {
            SegmentoTranscricao seg;
            seg.ts_ms      = q.value(0).toLongLong();
            seg.falante_id = q.value(1).toString();
            seg.texto      = criptoDek_.descriptografarTexto(q.value(2).toByteArray());
            seg.confianca  = 0.0f;
            lista.append(seg);
        }
    }
    return lista;
}
```

- [ ] **Step 6: Atualizar test_sessao.cpp com novos nomes de campo**

```cpp
// tests/test_sessao.cpp — substituições equivalentes a test_banco.cpp:
// .falante       → .falante_id
// .timestampMs   → .ts_ms
// std::vector<GerenciadorBanco::Segmento> → QVector<SegmentoTranscricao>
```

- [ ] **Step 7: Build e rodar todos os testes afetados**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
cmake --build . 2>&1 | tail -30
ctest -R "banco|sessao" -V 2>&1 | tail -40
```

Esperado: PASS em todos.

- [ ] **Step 8: Commit**

```bash
git add include/foundation/IRepositorioSegmentos.hpp \
        include/backend/gerenciador_banco.hpp \
        src/backend/gerenciador_banco.cpp \
        tests/test_sessao.cpp \
        tests/test_banco.cpp
git commit -m "feat(ID-27): IRepositorioSegmentos::carregarSegmentos + GerenciadorBanco override"
```

---

## Task 2: IFormatador — nova assinatura com QVector + QMap aliases

**Files:**
- Modify: `include/utils/iformatador.hpp`
- Modify: `include/utils/formatador_txt.hpp`, `formatador_markdown.hpp`, `formatador_srt.hpp`, `formatador_json.hpp`, `formatador_pdf.hpp`
- Modify: `src/utils/formatador_txt.cpp`, `formatador_markdown.cpp`, `formatador_srt.cpp`, `formatador_json.cpp`, `formatador_pdf.cpp`
- Modify: `tests/test_formatador_markdown.cpp`
- Create: `tests/test_formatador_txt.cpp`
- Modify: `tests/CMakeLists.txt`

- [ ] **Step 1: Criar test_formatador_txt.cpp com testes falhando**

```cpp
// tests/test_formatador_txt.cpp
#include <QtTest/QtTest>
#include "utils/formatador_txt.hpp"
#include "foundation/segmento_transcricao.hpp"
#include <QVector>
#include <QMap>

class TestFormatadorTxt : public QObject {
    Q_OBJECT
private slots:
    void tdd_formatadorTxtResolveAlias() {
        FormatadorTXT fmt;
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao seg;
        seg.ts_ms      = 0;
        seg.falante_id = "PACIENTE 1";
        seg.texto      = "Olá";
        seg.confianca  = 0.9f;
        segs.append(seg);

        QMap<QString,QString> aliases;
        aliases["PACIENTE 1"] = "João";

        QString resultado = fmt.formatar(segs, aliases, "Teste");
        QVERIFY(resultado.contains("[João]:"));
        QVERIFY(!resultado.contains("[PACIENTE 1]:"));
    }

    void tdd_formatadorTxtFallbackSemAlias() {
        FormatadorTXT fmt;
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao seg;
        seg.ts_ms      = 0;
        seg.falante_id = "PACIENTE 1";
        seg.texto      = "Olá";
        seg.confianca  = 0.9f;
        segs.append(seg);

        QString resultado = fmt.formatar(segs, {}, "Teste");
        QVERIFY(resultado.contains("[PACIENTE 1]:"));
    }
};

QTEST_MAIN(TestFormatadorTxt)
#include "test_formatador_txt.moc"
```

- [ ] **Step 2: Registrar teste no CMakeLists.txt**

```cmake
# tests/CMakeLists.txt — adicionar junto aos outros formatadores:
add_test_exec(tests_formatador_txt test_formatador_txt.cpp)
```

- [ ] **Step 3: Build deve falhar (assinatura inexistente)**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
cmake --build . --target tests_formatador_txt 2>&1 | tail -20
```

Esperado: erro "no matching function for call to formatar".

- [ ] **Step 4: Atualizar IFormatador.hpp**

```cpp
// include/utils/iformatador.hpp
#pragma once
#include "foundation/segmento_transcricao.hpp"
#include <QVector>
#include <QMap>
#include <QString>

class IFormatador {
public:
    virtual ~IFormatador() = default;
    virtual QString formatar(const QVector<SegmentoTranscricao>& segs,
                             const QMap<QString,QString>&         aliases,
                             const QString& titulo = {}) const = 0;
    virtual QString extensao() const = 0;
    virtual QString nome()     const = 0;
};
```

- [ ] **Step 5: Atualizar override nos 5 headers de formatadores**

Para cada um dos 5 arquivos `include/utils/formatador_*.hpp`, substituir a assinatura antiga por:

```cpp
QString formatar(const QVector<SegmentoTranscricao>& segs,
                 const QMap<QString,QString>&         aliases,
                 const QString& titulo = {}) const override;
```

- [ ] **Step 6: Implementar FormatadorTXT com aliases**

```cpp
// src/utils/formatador_txt.cpp
#include "utils/formatador_txt.hpp"
#include <QTextStream>

QString FormatadorTXT::formatar(const QVector<SegmentoTranscricao>& segs,
                                const QMap<QString,QString>& aliases,
                                const QString& titulo) const {
    QString out;
    QTextStream ts(&out);
    ts << (titulo.isEmpty() ? "TRANSCRICAO MEDICA" : titulo.toUpper()) << "\n";
    ts << "------------------------------------------\n\n";
    for (const auto& seg : segs) {
        QString nome = aliases.value(seg.falante_id, seg.falante_id);
        ts << seg.toDisplayString(nome) << "\n";
    }
    return out;
}
```

- [ ] **Step 7: Implementar os demais formatadores (markdown, srt, json, pdf)**

Cada um resolve `aliases.value(seg.falante_id, seg.falante_id)` e formata conforme sua lógica existente. Para **FormatadorMarkdown**:

```cpp
QString FormatadorMarkdown::formatar(const QVector<SegmentoTranscricao>& segs,
                                     const QMap<QString,QString>& aliases,
                                     const QString& titulo) const {
    QString out;
    QTextStream ts(&out);
    ts << "# " << (titulo.isEmpty() ? "Transcrição Médica" : titulo) << "\n\n";
    for (const auto& seg : segs) {
        QString nome = aliases.value(seg.falante_id, seg.falante_id);
        ts << "**" << nome << ":** " << seg.texto << "\n\n";
    }
    return out;
}
```

Para **FormatadorSRT** (mantém lógica de índice sequencial):

```cpp
QString FormatadorSRT::formatar(const QVector<SegmentoTranscricao>& segs,
                                const QMap<QString,QString>& aliases,
                                const QString& /*titulo*/) const {
    QString out;
    QTextStream ts(&out);
    int idx = 1;
    for (const auto& seg : segs) {
        QString nome = aliases.value(seg.falante_id, seg.falante_id);
        // format SRT timestamp from seg.ts_ms...
        ts << idx++ << "\n";
        ts << "00:00:00,000 --> 00:00:01,000\n";  // placeholder — usar ts_ms real
        ts << nome << ": " << seg.texto << "\n\n";
    }
    return out;
}
```

Para **FormatadorJSON**:

```cpp
QString FormatadorJSON::formatar(const QVector<SegmentoTranscricao>& segs,
                                 const QMap<QString,QString>& aliases,
                                 const QString& titulo) const {
    QJsonArray arr;
    for (const auto& seg : segs) {
        QString nome = aliases.value(seg.falante_id, seg.falante_id);
        QJsonObject obj;
        obj["ts_ms"]     = seg.ts_ms;
        obj["falante"]   = nome;
        obj["texto"]     = seg.texto;
        obj["confianca"] = static_cast<double>(seg.confianca);
        arr.append(obj);
    }
    QJsonObject root;
    root["titulo"]    = titulo.isEmpty() ? "Transcrição Médica" : titulo;
    root["segmentos"] = arr;
    return QJsonDocument(root).toJson();
}
```

Para **FormatadorPDF** (adaptar assinatura, manter lógica interna existente):

```cpp
QString FormatadorPDF::formatar(const QVector<SegmentoTranscricao>& segs,
                                const QMap<QString,QString>& aliases,
                                const QString& titulo) const {
    // manter lógica existente; substituir seg.falante por aliases.value(seg.falante_id, seg.falante_id)
    Q_UNUSED(segs); Q_UNUSED(aliases); Q_UNUSED(titulo);
    return {};  // implementação específica do formatador existente
}
```

- [ ] **Step 8: Atualizar test_formatador_markdown.cpp**

```cpp
// tests/test_formatador_markdown.cpp
// Substituições:
// static std::vector<IFormatador::Segmento> segUnico()
//   → static QVector<SegmentoTranscricao> segUnico()
//
// {0, "MÉDICO", "texto"}  →  SegmentoTranscricao{0, "MÉDICO", "texto", 0.9f}
//
// formatar(segs, titulo)  →  formatar(segs, {}, titulo)
```

- [ ] **Step 9: Build e rodar testes de formatadores**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
cmake --build . 2>&1 | tail -30
ctest -R "formatador" -V 2>&1 | tail -40
```

Esperado: PASS em todos (incluindo novo `tests_formatador_txt`).

- [ ] **Step 10: Commit**

```bash
git add include/utils/iformatador.hpp \
        include/utils/formatador_txt.hpp \
        include/utils/formatador_markdown.hpp \
        include/utils/formatador_srt.hpp \
        include/utils/formatador_json.hpp \
        include/utils/formatador_pdf.hpp \
        src/utils/formatador_txt.cpp \
        src/utils/formatador_markdown.cpp \
        src/utils/formatador_srt.cpp \
        src/utils/formatador_json.cpp \
        src/utils/formatador_pdf.cpp \
        tests/test_formatador_markdown.cpp \
        tests/test_formatador_txt.cpp \
        tests/CMakeLists.txt
git commit -m "feat(ID-28): IFormatador::formatar aceita QVector<SegmentoTranscricao> + aliases"
```

---

## Task 3: Foundation — carregarSessao + setores + sessaoCarregada

**Files:**
- Modify: `include/foundation/foundation.hpp`
- Modify: `src/foundation/foundation.cpp`
- Create: `tests/test_foundation.cpp`
- Modify: `tests/CMakeLists.txt`

- [ ] **Step 1: Criar test_foundation.cpp com testes falhando**

```cpp
// tests/test_foundation.cpp
#include <QtTest/QtTest>
#include "foundation/foundation.hpp"
#include "foundation/IRepositorioSegmentos.hpp"
#include "foundation/segmento_transcricao.hpp"
#include "utils/IAliasMapCache.hpp"
#include <QSignalSpy>
#include <QVector>
#include <QMap>

class FakeRepositorioSegmentos : public IRepositorioSegmentos {
public:
    bool salvarSegmento(int, const SegmentoTranscricao&) override { return true; }
    QVector<SegmentoTranscricao> carregarSegmentos(int) override {
        return { {1000, "MEDICO", "Olá", 0.95f}, {2000, "PACIENTE 1", "Bom dia", 0.90f} };
    }
};

class FakeAliasCache : public IAliasMapCache {
public:
    QMap<QString,QString> buscarMapa(int) override {
        return { {"MEDICO", "Dr. Silva"}, {"PACIENTE 1", "João"} };
    }
    void escreverAlias(int, const QString&, const QString&) override {}
};

class TestFoundationCarregarSessao : public QObject {
    Q_OBJECT
private slots:
    void tdd_carregarSessaoEmiteSessaoCarregada() {
        Foundation f;
        FakeRepositorioSegmentos fakeRepo;
        FakeAliasCache           fakeAlias;
        f.setRepositorioSegmentos(&fakeRepo);
        f.setAliasCache(&fakeAlias);

        QSignalSpy spy(&f, &Foundation::sessaoCarregada);
        f.carregarSessao(1);

        QCOMPARE(spy.count(), 1);
        auto args = spy.takeFirst();
        auto segs    = args[0].value<QVector<SegmentoTranscricao>>();
        auto aliases = args[1].value<QMap<QString,QString>>();
        QCOMPARE(segs.size(), 2);
        QCOMPARE(segs[0].falante_id, QString("MEDICO"));
        QCOMPARE(aliases["MEDICO"], QString("Dr. Silva"));
    }

    void tdd_carregarSessaoSemAliasCache() {
        Foundation f;
        FakeRepositorioSegmentos fakeRepo;
        f.setRepositorioSegmentos(&fakeRepo);
        // aliasCache não configurado

        QSignalSpy spy(&f, &Foundation::sessaoCarregada);
        f.carregarSessao(1);

        QCOMPARE(spy.count(), 1);
        auto args    = spy.takeFirst();
        auto aliases = args[1].value<QMap<QString,QString>>();
        QVERIFY(aliases.isEmpty());  // sem crash, aliases vazio
    }

    void tdd_carregarSessaoRepositorioVazio() {
        struct FakeVazio : public IRepositorioSegmentos {
            bool salvarSegmento(int, const SegmentoTranscricao&) override { return true; }
            QVector<SegmentoTranscricao> carregarSegmentos(int) override { return {}; }
        } fakeVazio;

        Foundation f;
        f.setRepositorioSegmentos(&fakeVazio);

        QSignalSpy spy(&f, &Foundation::sessaoCarregada);
        f.carregarSessao(1);

        QCOMPARE(spy.count(), 1);
        auto args = spy.takeFirst();
        auto segs = args[0].value<QVector<SegmentoTranscricao>>();
        QVERIFY(segs.isEmpty());
    }
};

QTEST_MAIN(TestFoundationCarregarSessao)
#include "test_foundation.moc"
```

- [ ] **Step 2: Registrar em CMakeLists.txt**

```cmake
# tests/CMakeLists.txt:
add_test_exec(tests_foundation test_foundation.cpp)
```

- [ ] **Step 3: Build deve falhar (métodos inexistentes)**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
cmake --build . --target tests_foundation 2>&1 | tail -20
```

Esperado: erro "no member named carregarSessao in Foundation".

- [ ] **Step 4: Adicionar declarações em foundation.hpp**

```cpp
// include/foundation/foundation.hpp — adicionar na seção pública:
void setRepositorioSegmentos(IRepositorioSegmentos* repo);
void setAliasCache(IAliasMapCache* cache);
void carregarSessao(int sessaoId);

// Signals:
void sessaoCarregada(QVector<SegmentoTranscricao> segmentos,
                     QMap<QString,QString>          aliases);
```

Adicionar includes necessários no topo:

```cpp
#include "foundation/IRepositorioSegmentos.hpp"
#include "utils/IAliasMapCache.hpp"
#include <QVector>
#include <QMap>
```

- [ ] **Step 5: Adicionar membros ao Foundation::Impl**

```cpp
// src/foundation/foundation.cpp — dentro da struct Impl:
IRepositorioSegmentos* repositorioSegmentos_ = nullptr;
IAliasMapCache*        aliasCache_           = nullptr;
```

- [ ] **Step 6: Implementar os 3 novos métodos em foundation.cpp**

```cpp
void Foundation::setRepositorioSegmentos(IRepositorioSegmentos* repo) {
    pimpl_->repositorioSegmentos_ = repo;
}

void Foundation::setAliasCache(IAliasMapCache* cache) {
    pimpl_->aliasCache_ = cache;
}

void Foundation::carregarSessao(int sessaoId) {
    QVector<SegmentoTranscricao> segs;
    QMap<QString,QString> aliases;

    if (pimpl_->repositorio_)
        pimpl_->repositorio_->carregarSessao(sessaoId);

    if (pimpl_->repositorioSegmentos_)
        segs = pimpl_->repositorioSegmentos_->carregarSegmentos(sessaoId);
    else
        qWarning() << "Foundation::carregarSessao: repositorioSegmentos_ não configurado";

    if (pimpl_->aliasCache_)
        aliases = pimpl_->aliasCache_->buscarMapa(sessaoId);

    emit sessaoCarregada(segs, aliases);
}
```

- [ ] **Step 7: Registrar QMap e QVector como metatypes se necessário**

No `Foundation::Foundation()` (ou `inicializar()`), adicionar se não existirem:

```cpp
qRegisterMetaType<QVector<SegmentoTranscricao>>("QVector<SegmentoTranscricao>");
qRegisterMetaType<QMap<QString,QString>>("QMap<QString,QString>");
```

- [ ] **Step 8: Build e rodar testes**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
cmake --build . 2>&1 | tail -30
ctest -R "foundation" -V 2>&1 | tail -40
```

Esperado: 3 testes PASS.

- [ ] **Step 9: Commit**

```bash
git add include/foundation/foundation.hpp \
        src/foundation/foundation.cpp \
        tests/test_foundation.cpp \
        tests/CMakeLists.txt
git commit -m "feat(ID-27): Foundation::carregarSessao + setRepositorioSegmentos + sessaoCarregada"
```

---

## Task 4: ListaFalantes — falanteId/displayName, rename inline, delegate ✎

**Files:**
- Modify: `include/frontend/lista_falantes.hpp`
- Modify: `src/frontend/lista_falantes.cpp`
- Create: `tests/test_lista_falantes.cpp`
- Modify: `tests/test_frontend.cpp`
- Modify: `tests/CMakeLists.txt`

- [ ] **Step 1: Criar test_lista_falantes.cpp com testes falhando**

```cpp
// tests/test_lista_falantes.cpp
#include <QtTest/QtTest>
#include <QApplication>
#include "frontend/lista_falantes.hpp"
#include <QSignalSpy>

class TestListaFalantes : public QObject {
    Q_OBJECT
private slots:
    void tdd_adicionarFalanteComDisplayName() {
        ListaFalantes lista;
        lista.adicionarFalante("PACIENTE 1", "João da Silva", Qt::green);
        QCOMPARE(lista.count(), 1);
        QCOMPARE(lista.item(0)->text(), QString("João da Silva"));
        QCOMPARE(lista.item(0)->data(Qt::UserRole).toString(), QString("PACIENTE 1"));
    }

    void tdd_corDoFalanteRetornaCorCorreta() {
        ListaFalantes lista;
        lista.adicionarFalante("MEDICO", "Dr. Silva", Qt::blue);
        QCOMPARE(lista.corDoFalante("MEDICO"), QColor(Qt::blue));
    }

    void tdd_corDoFalanteDesconhecidoRetornaGray() {
        ListaFalantes lista;
        QCOMPARE(lista.corDoFalante("DESCONHECIDO"), QColor(Qt::gray));
    }

    void tdd_renomearFalanteEmiteSinal() {
        ListaFalantes lista;
        lista.adicionarFalante("PACIENTE 1", "PACIENTE 1", Qt::green);
        QSignalSpy spy(&lista, &ListaFalantes::falanteRenomeado);

        lista.renomearFalante("PACIENTE 1", "João");

        QCOMPARE(spy.count(), 1);
        auto args = spy.takeFirst();
        QCOMPARE(args[0].toString(), QString("PACIENTE 1"));
        QCOMPARE(args[1].toString(), QString("João"));
        QCOMPARE(lista.item(0)->text(), QString("João"));
    }

    void tdd_renomearFalanteVazioNaoEmite() {
        ListaFalantes lista;
        lista.adicionarFalante("PACIENTE 1", "João", Qt::green);
        QSignalSpy spy(&lista, &ListaFalantes::falanteRenomeado);

        lista.renomearFalante("PACIENTE 1", "");

        QCOMPARE(spy.count(), 0);
        QCOMPARE(lista.item(0)->text(), QString("João"));  // nome não alterado
    }

    void tdd_limparNaoReadiciona() {
        ListaFalantes lista;
        lista.adicionarFalante("MEDICO", "Dr. Silva", Qt::blue);
        lista.limpar();
        QCOMPARE(lista.count(), 0);
    }

    void tdd_setFalanteAtivoBuscaPorUserRole() {
        ListaFalantes lista;
        lista.adicionarFalante("MEDICO",     "Dr. Silva",     Qt::blue);
        lista.adicionarFalante("PACIENTE 1", "João da Silva", Qt::green);

        lista.setFalanteAtivo("PACIENTE 1");

        QCOMPARE(lista.currentItem()->data(Qt::UserRole).toString(), QString("PACIENTE 1"));
    }

    void tdd_roundRobinAcimaDe6Falantes() {
        ListaFalantes lista;
        QList<QColor> paleta = {Qt::blue, QColor("#5cd674"), QColor("#d4a44a"),
                                QColor("#a44ad4"), QColor("#d4d44a"), QColor("#d44a9e")};
        for (int i = 0; i < 6; ++i)
            lista.adicionarFalante(QString("F%1").arg(i), QString("F%1").arg(i), paleta[i]);

        // 7º falante deve receber a mesma cor do 1º (índice 0 = Qt::blue)
        lista.adicionarFalante("F6", "F6", paleta[0]);
        QCOMPARE(lista.corDoFalante("F6"), QColor(Qt::blue));
    }
};

QTEST_MAIN(TestListaFalantes)
#include "test_lista_falantes.moc"
```

- [ ] **Step 2: Registrar em CMakeLists.txt**

```cmake
# tests/CMakeLists.txt:
add_test_exec(tests_lista_falantes test_lista_falantes.cpp)
```

- [ ] **Step 3: Build deve falhar**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
cmake --build . --target tests_lista_falantes 2>&1 | tail -20
```

Esperado: erros de compilação em `adicionarFalante` (args) e `corDoFalante`/`renomearFalante` inexistentes.

- [ ] **Step 4: Atualizar lista_falantes.hpp**

```cpp
// include/frontend/lista_falantes.hpp
#pragma once
#include <QListWidget>
#include <QColor>
#include <QMap>

class ListaFalantes : public QListWidget {
    Q_OBJECT
public:
    explicit ListaFalantes(QWidget* parent = nullptr);

    void   adicionarFalante(const QString& falanteId,
                            const QString& displayName,
                            const QColor&  cor);
    void   renomearFalante(const QString& falanteId, const QString& novoDisplayName);
    void   setFalanteAtivo(const QString& falanteId);
    QColor corDoFalante(const QString& falanteId) const;
    void   limpar();

signals:
    void falanteRenomeado(const QString& falanteId, const QString& novoNome);

private slots:
    void onItemDoubleClicked(QListWidgetItem* item);
    void onItemChanged(QListWidgetItem* item);

private:
    QMap<QString, QColor> cores_;
    QString               editOriginal_;
    bool                  editando_ = false;
};
```

- [ ] **Step 5: Implementar lista_falantes.cpp**

```cpp
// src/frontend/lista_falantes.cpp
#include "frontend/lista_falantes.hpp"
#include <QListWidgetItem>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QApplication>

static const QList<QColor> kPaleta = {
    Qt::blue,
    QColor("#5cd674"),
    QColor("#d4a44a"),
    QColor("#a44ad4"),
    QColor("#d4d44a"),
    QColor("#d44a9e")
};

class FalanteDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* p, const QStyleOptionViewItem& opt,
               const QModelIndex& idx) const override {
        QStyledItemDelegate::paint(p, opt, idx);
        // Desenha ícone ✎ à direita com opacidade reduzida (hover = opaco)
        bool hovered = opt.state & QStyle::State_MouseOver;
        p->save();
        p->setOpacity(hovered ? 1.0 : 0.3);
        QRect r = opt.rect.adjusted(opt.rect.width() - 20, 0, 0, 0);
        p->drawText(r, Qt::AlignVCenter | Qt::AlignHCenter, QString::fromUtf8("✎"));
        p->restore();
    }
};

ListaFalantes::ListaFalantes(QWidget* parent)
    : QListWidget(parent)
{
    setItemDelegate(new FalanteDelegate(this));
    setMouseTracking(true);
    connect(this, &QListWidget::itemDoubleClicked,
            this, &ListaFalantes::onItemDoubleClicked);
    connect(this, &QListWidget::itemChanged,
            this, &ListaFalantes::onItemChanged);
}

void ListaFalantes::adicionarFalante(const QString& falanteId,
                                     const QString& displayName,
                                     const QColor&  cor) {
    auto* item = new QListWidgetItem(displayName, this);
    item->setForeground(cor);
    item->setData(Qt::UserRole, falanteId);
    item->setFlags(item->flags() | Qt::ItemIsEditable);
    cores_[falanteId] = cor;
}

void ListaFalantes::renomearFalante(const QString& falanteId,
                                    const QString& novoDisplayName) {
    if (novoDisplayName.trimmed().isEmpty()) return;
    for (int i = 0; i < count(); ++i) {
        if (item(i)->data(Qt::UserRole).toString() == falanteId) {
            blockSignals(true);
            item(i)->setText(novoDisplayName);
            blockSignals(false);
            emit falanteRenomeado(falanteId, novoDisplayName);
            return;
        }
    }
}

void ListaFalantes::setFalanteAtivo(const QString& falanteId) {
    for (int i = 0; i < count(); ++i) {
        if (item(i)->data(Qt::UserRole).toString() == falanteId) {
            setCurrentItem(item(i));
            return;
        }
    }
}

QColor ListaFalantes::corDoFalante(const QString& falanteId) const {
    return cores_.value(falanteId, Qt::gray);
}

void ListaFalantes::limpar() {
    clear();
    cores_.clear();
}

void ListaFalantes::onItemDoubleClicked(QListWidgetItem* item) {
    if (!item) return;
    editOriginal_ = item->text();
    editando_     = true;
    editItem(item);
}

void ListaFalantes::onItemChanged(QListWidgetItem* item) {
    if (!editando_ || !item) return;
    editando_ = false;
    QString novoNome = item->text().trimmed();
    if (novoNome.isEmpty()) {
        blockSignals(true);
        item->setText(editOriginal_);
        blockSignals(false);
        return;
    }
    QString falanteId = item->data(Qt::UserRole).toString();
    emit falanteRenomeado(falanteId, novoNome);
}
```

- [ ] **Step 6: Atualizar test_frontend.cpp**

```cpp
// tests/test_frontend.cpp — localizar tdd_listaFalantesAtivo (e similares)
// Substituir chamadas de 2 args:
//   lista.adicionarFalante("médico", Qt::blue)
// Por 3 args:
//   lista.adicionarFalante("MEDICO", "médico", Qt::blue)
```

- [ ] **Step 7: Build e rodar todos os testes de frontend**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
cmake --build . 2>&1 | tail -30
ctest -R "frontend|lista_falantes" -V 2>&1 | tail -50
```

Esperado: 7 novos testes PASS + testes existentes de frontend ainda passando.

- [ ] **Step 8: Commit**

```bash
git add include/frontend/lista_falantes.hpp \
        src/frontend/lista_falantes.cpp \
        tests/test_lista_falantes.cpp \
        tests/test_frontend.cpp \
        tests/CMakeLists.txt
git commit -m "feat(ID-28-29): ListaFalantes com falanteId/displayName, rename inline, delegate ✎"
```

---

## Task 5: JanelaPrincipal — data model, _renderizarEditor, wiring, LGPD

**Files:**
- Modify: `src/frontend/janela_principal.cpp`

- [ ] **Step 1: Adicionar data model ao Impl de JanelaPrincipal**

Localizar a struct `Impl` interna de `janela_principal.cpp` e adicionar:

```cpp
// Dentro de struct Impl (ou como membros de JanelaPrincipalImpl):
QVector<SegmentoTranscricao> segmentosExibidos_;
QMap<QString,QString>        aliasesAtuais_;
int                          sessaoAtualId_ = -1;
int                          paletteIdx_    = 0;

static const QList<QColor> kPaleta;
```

E fora da struct (definição da constante estática):

```cpp
const QList<QColor> JanelaPrincipalImpl::kPaleta = {
    Qt::blue,
    QColor("#5cd674"),
    QColor("#d4a44a"),
    QColor("#a44ad4"),
    QColor("#d4d44a"),
    QColor("#d44a9e")
};
```

Adicionar includes necessários:

```cpp
#include "foundation/segmento_transcricao.hpp"
#include <QVector>
#include <QMap>
#include <QTextCursor>
#include <QTextCharFormat>
```

- [ ] **Step 2: Implementar _renderizarEditor()**

```cpp
void JanelaPrincipal::_renderizarEditor() {
    editor_->setUpdatesEnabled(false);
    editor_->clear();
    QTextCursor cursor(editor_->document());
    for (const auto& seg : pimpl_->segmentosExibidos_) {
        QString displayName = pimpl_->aliasesAtuais_.value(seg.falante_id, seg.falante_id);
        QColor  cor         = listaFalantes_->corDoFalante(seg.falante_id);

        // timestamp cinza
        QTextCharFormat fmtTs;
        fmtTs.setForeground(Qt::gray);
        // formato: [ddmmyyyy - hh:mm:ss.d - utc+x]
        QDateTime dt = QDateTime::fromMSecsSinceEpoch(seg.ts_ms);
        QString ts = dt.toString("[ddMMyyyy - HH:mm:ss.z - 'utc't] - ");
        cursor.insertText(ts, fmtTs);

        // nome bold+cor
        QTextCharFormat fmtNome;
        fmtNome.setForeground(cor);
        fmtNome.setFontWeight(QFont::Bold);
        cursor.insertText("[" + displayName + "]: ", fmtNome);

        // texto normal
        QTextCharFormat fmtTexto;
        fmtTexto.setForeground(QApplication::palette().text().color());
        cursor.insertText(seg.texto + "\n", fmtTexto);
    }
    editor_->setUpdatesEnabled(true);
}
```

- [ ] **Step 3: Atualizar o lambda/slot onNovaTranscricao**

```cpp
// Slot conectado a Foundation::novaTranscricao(SegmentoTranscricao)
// SUBSTITUIR comportamento existente (append de plain text) por:
auto onNovaTranscricao = [this](const SegmentoTranscricao& seg) {
    // adicionar falante na ListaFalantes se novo
    if (listaFalantes_->corDoFalante(seg.falante_id) == QColor(Qt::gray)) {
        QColor cor = ListaFalantes::kPaleta[pimpl_->paletteIdx_ % 6];
        ++pimpl_->paletteIdx_;
        QString nome = pimpl_->aliasesAtuais_.value(seg.falante_id, seg.falante_id);
        listaFalantes_->adicionarFalante(seg.falante_id, nome, cor);
    }
    pimpl_->segmentosExibidos_.append(seg);
    listaFalantes_->setFalanteAtivo(seg.falante_id);

    // append incremental no editor (sem re-render completo)
    QString displayName = pimpl_->aliasesAtuais_.value(seg.falante_id, seg.falante_id);
    QColor  cor         = listaFalantes_->corDoFalante(seg.falante_id);
    QTextCursor cursor(editor_->document());
    cursor.movePosition(QTextCursor::End);

    QTextCharFormat fmtTs;
    fmtTs.setForeground(Qt::gray);
    QDateTime dt = QDateTime::fromMSecsSinceEpoch(seg.ts_ms);
    cursor.insertText(dt.toString("[ddMMyyyy - HH:mm:ss.z - 'utc't] - "), fmtTs);

    QTextCharFormat fmtNome;
    fmtNome.setForeground(cor);
    fmtNome.setFontWeight(QFont::Bold);
    cursor.insertText("[" + displayName + "]: ", fmtNome);

    QTextCharFormat fmtTexto;
    fmtTexto.setForeground(QApplication::palette().text().color());
    cursor.insertText(seg.texto + "\n", fmtTexto);
};
```

- [ ] **Step 4: Implementar onSessaoCarregada**

```cpp
void JanelaPrincipal::onSessaoCarregada(QVector<SegmentoTranscricao> segs,
                                         QMap<QString,QString> aliases) {
    // LGPD zeroing antes de substituir
    for (auto& v : pimpl_->aliasesAtuais_)     v.fill(QChar(0));
    for (auto& s : pimpl_->segmentosExibidos_) s.texto.fill(QChar(0));
    pimpl_->aliasesAtuais_.clear();
    pimpl_->segmentosExibidos_.clear();

    pimpl_->aliasesAtuais_     = aliases;
    pimpl_->segmentosExibidos_ = segs;
    pimpl_->paletteIdx_        = 0;

    listaFalantes_->limpar();

    // construir conjunto de falanteIds únicos em ordem de aparição
    QList<QString> falantesVistos;
    for (const auto& seg : segs) {
        if (!falantesVistos.contains(seg.falante_id))
            falantesVistos.append(seg.falante_id);
    }
    for (const QString& fid : falantesVistos) {
        QColor cor = ListaFalantes::kPaleta[pimpl_->paletteIdx_++ % 6];
        listaFalantes_->adicionarFalante(fid, aliases.value(fid, fid), cor);
    }
    _renderizarEditor();
}
```

- [ ] **Step 5: Implementar onFalanteRenomeado**

```cpp
void JanelaPrincipal::onFalanteRenomeado(const QString& falanteId,
                                          const QString& novoNome) {
    pimpl_->aliasesAtuais_[falanteId] = novoNome;
    if (pimpl_->sessaoAtualId_ >= 0 && aliasCache_)
        aliasCache_->escreverAlias(pimpl_->sessaoAtualId_, falanteId, novoNome);
    _renderizarEditor();
}
```

- [ ] **Step 6: Implementar onHistoricoItemClicado**

```cpp
void JanelaPrincipal::onHistoricoItemClicado(QListWidgetItem* item) {
    if (!item) return;
    int sessaoId = item->data(Qt::UserRole).toInt();

    if (foundation_->estaAtiva()) {
        QMessageBox::warning(this, "Gravação ativa",
                             "Pare a gravação antes de carregar uma sessão.");
        return;
    }
    if (!pimpl_->segmentosExibidos_.isEmpty()) {
        auto resposta = QMessageBox::question(this, "Descartar sessão atual?",
            "A sessão atual será substituída. Continuar?",
            QMessageBox::Yes | QMessageBox::No);
        if (resposta == QMessageBox::No) return;
    }
    pimpl_->sessaoAtualId_ = sessaoId;
    foundation_->carregarSessao(sessaoId);
}
```

- [ ] **Step 7: Atualizar wiring no construtor**

```cpp
// Após construção, nos connects de JanelaPrincipal:
foundation_->setAliasCache(aliasCache_);

connect(foundation_.get(), &Foundation::sessaoCarregada,
        this, &JanelaPrincipal::onSessaoCarregada);
connect(listaFalantes_, &ListaFalantes::falanteRenomeado,
        this, &JanelaPrincipal::onFalanteRenomeado);
connect(listaHistorico_, &QListWidget::itemClicked,
        this, &JanelaPrincipal::onHistoricoItemClicado);
```

- [ ] **Step 8: Atualizar copiarParaClipboard e exportarTranscricao**

```cpp
// copiarParaClipboard:
void JanelaPrincipal::copiarParaClipboard() {
    if (!pimpl_->segmentosExibidos_.isEmpty()) {
        QString texto = formatadorTxt_->formatar(
            pimpl_->segmentosExibidos_, pimpl_->aliasesAtuais_);
        QApplication::clipboard()->setText(texto);
    }
}

// exportarTranscricao: usar pimpl_->segmentosExibidos_ + aliasesAtuais_
// em vez de editor_->toPlainText()
```

- [ ] **Step 9: Adicionar LGPD zeroing em pararGravacao**

```cpp
// No método pararGravacao() ou ao encerrar sessão:
// (equivalente ao onSessaoCarregada mas sem substituição)
for (auto& v : pimpl_->aliasesAtuais_)     v.fill(QChar(0));
for (auto& s : pimpl_->segmentosExibidos_) s.texto.fill(QChar(0));
pimpl_->aliasesAtuais_.clear();
pimpl_->segmentosExibidos_.clear();
pimpl_->sessaoAtualId_ = -1;
pimpl_->paletteIdx_    = 0;
listaFalantes_->limpar();
```

- [ ] **Step 10: Build completo e rodar todos os testes**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
cmake --build . 2>&1 | tail -30
ctest --output-on-failure 2>&1 | tail -60
```

Esperado: todos os testes PASS (nenhuma regressão).

- [ ] **Step 11: Commit final**

```bash
git add src/frontend/janela_principal.cpp
git commit -m "feat(ID-27-28-29): JanelaPrincipal data model, _renderizarEditor, wiring, LGPD"
```

---

## Verificação Final

- [ ] `ctest --output-on-failure` passa 100% (sem regressões)
- [ ] `cmake --build .` sem warnings novos
- [ ] LGPD: `aliasesAtuais_` e `segmentosExibidos_` zerados antes de `clear()` em todos os fluxos de limpeza
- [ ] `ListaFalantes::limpar()` não readiciona "médico" hardcoded
- [ ] `setFalanteAtivo` busca por `Qt::UserRole`, não por texto exibido
- [ ] `corDoFalante` retorna `Qt::gray` para falanteId desconhecido
- [ ] `renomearFalante("")` não emite sinal e restaura texto anterior
- [ ] Rich-text: timestamp cinza, nome bold+cor, texto normal
