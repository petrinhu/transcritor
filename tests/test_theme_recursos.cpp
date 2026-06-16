/**
 * @file test_theme_recursos.cpp
 * @brief Regressão do bug crítico de tema: QSS embarcado em static lib não carregava.
 *
 * Causa-raiz: os recursos Qt (QSS de tema, dicionários :/data/ JSON, ícones) são
 * compilados DENTRO da static lib `transcritor_core`. Recursos em static lib NÃO se
 * auto-inicializam — o linker descarta o construtor global do .qrc. Sem
 * `Q_INIT_RESOURCE(resources)` (que `main.cpp` precisava ter e não tinha), o prefixo
 * `:/` ficava vazio em runtime: `ThemeManager::applyTheme` logava "Falha ao carregar
 * QSS" e o app herdava o tema escuro do KDE — o botão de alternar não tinha efeito.
 *
 * Este teste espelha o caminho de PRODUÇÃO: chama Q_INIT_RESOURCE no initTestCase
 * (como o main.cpp faz) e prova que:
 *   1. os QSS de tema existem como recurso e carregam não-vazios;
 *   2. aplicarTema(Light) e aplicarTema(Dark) produzem stylesheets não-vazios e
 *      DIFERENTES entre si (a troca tem efeito observável);
 *   3. os dicionários :/data/ JSON também passam a existir (fix de quebra do
 *      SanitizadorMedico "JSON de siglas em formato inválido").
 *
 * Sob QT_QPA_PLATFORM=offscreen (forçado pelo ctest) setStyleSheet é no-op visual,
 * mas qApp->styleSheet() devolve a string aplicada — suficiente para a asserção.
 */

#include "middleware/gerenciador_dicionario.hpp"
#include "utils/theme_manager.hpp"
#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtTest>

class TestThemeRecursos : public QObject {
    Q_OBJECT

    // Extrai o valor de uma propriedade QSS de um bloco. Ancorada em início de declaração
    // (após '{' ou ';') para NÃO casar substrings: "color" não pode casar dentro de
    // "selection-color"/"background-color", nem "background-color" dentro de
    // "selection-background-color".
    static QString extrairValor(const QString& bloco, const QString& prop) {
        const QRegularExpression re(QStringLiteral("(?:\\{|;)\\s*") +
                                    QRegularExpression::escape(prop) +
                                    QStringLiteral("\\s*:\\s*([^;}]+)"));
        const QRegularExpressionMatch m = re.match(bloco);
        return m.hasMatch() ? m.captured(1).trimmed() : QString();
    }

private slots:

    void initTestCase() {
        // Espelha main.cpp: sem isto, o prefixo :/ fica vazio (recursos em static lib).
        Q_INIT_RESOURCE(resources);
    }

    // arrange: recursos inicializados / act: existência / assert: QSS embarcados presentes
    void tdd_qssRecursosExistem() {
        QVERIFY2(QFile(":/styles/breeze_light.qss").exists(),
                 "QSS Light deve existir como recurso apos Q_INIT_RESOURCE");
        QVERIFY2(QFile(":/styles/breeze_dark.qss").exists(),
                 "QSS Dark deve existir como recurso apos Q_INIT_RESOURCE");
    }

    // arrange: recurso / act: leitura / assert: conteudo nao-vazio
    void tdd_qssCarregaNaoVazio() {
        QFile light(":/styles/breeze_light.qss");
        QVERIFY(light.open(QFile::ReadOnly));
        QVERIFY2(!light.readAll().isEmpty(), "QSS Light nao pode ser vazio");
        light.close();

        QFile dark(":/styles/breeze_dark.qss");
        QVERIFY(dark.open(QFile::ReadOnly));
        QVERIFY2(!dark.readAll().isEmpty(), "QSS Dark nao pode ser vazio");
        dark.close();
    }

    // arrange: ThemeManager / act: setTheme(Light) e (Dark) / assert: aplicado e distinto
    void tdd_aplicarTemaProduzStylesheetDistinto() {
        ThemeManager tm;

        tm.setTheme(ThemeManager::Theme::Light);
        const QString qssLight = qApp->styleSheet();
        QVERIFY2(!qssLight.isEmpty(), "setTheme(Light) deve aplicar stylesheet nao-vazio");

        tm.setTheme(ThemeManager::Theme::Dark);
        const QString qssDark = qApp->styleSheet();
        QVERIFY2(!qssDark.isEmpty(), "setTheme(Dark) deve aplicar stylesheet nao-vazio");

        QVERIFY2(qssLight != qssDark, "Light e Dark devem produzir stylesheets diferentes");
    }

    // ID-304: regressão do bug branco-no-branco. A área de transcrição (QTextEdit) ficava
    // ilegível no tema CLARO porque o corpo do texto era pintado com a palette global
    // (forçada escura no main.cpp = texto branco) sobre o fundo claro definido pelo QSS.
    // A correção fixou cor de texto explícita no bloco QTextEdit de cada QSS, casando com
    // o fundo do mesmo tema. Este teste prova que ambos os QSS declaram `color:` no
    // QTextEdit e que as cores de texto NÃO coincidem com o respectivo fundo.
    //
    // arrange: lê o QSS de cada tema / act: extrai background-color e color do QTextEdit /
    //          assert: ambos definidos e distintos (sem branco-no-branco / preto-no-preto).
    void tdd_qssTextEditTemCorDeTextoComContraste() {
        for (const QString& path : {QStringLiteral(":/styles/breeze_light.qss"),
                                    QStringLiteral(":/styles/breeze_dark.qss")}) {
            QFile f(path);
            QVERIFY2(f.open(QFile::ReadOnly), qPrintable("Falha ao abrir " + path));
            const QString qss = QString::fromUtf8(f.readAll());
            f.close();

            // Recorta o bloco "QTextEdit { ... }" para não casar com regras de outros widgets.
            const qsizetype ini = qss.indexOf("QTextEdit");
            QVERIFY2(ini >= 0, qPrintable("Bloco QTextEdit ausente em " + path));
            const qsizetype fim = qss.indexOf('}', ini);
            QVERIFY(fim > ini);
            const QString bloco = qss.mid(ini, fim - ini);

            const QString fundo = extrairValor(bloco, "background-color");
            const QString texto = extrairValor(bloco, "color");

            QVERIFY2(!fundo.isEmpty(), qPrintable("QTextEdit sem background-color em " + path));
            QVERIFY2(!texto.isEmpty(),
                     qPrintable("QTextEdit sem color (texto) explicito em " + path));
            QVERIFY2(QColor(fundo) != QColor(texto),
                     qPrintable("Texto igual ao fundo (ilegivel) em " + path));
        }
    }

    // arrange: recursos / act: existencia / assert: dicionarios :/data tambem carregam
    void tdd_dicionariosRecursoExistem() {
        QVERIFY2(QFile(":/data/siglas.json").exists(),
                 "siglas.json deve existir como recurso (fix de quebra do SanitizadorMedico)");
        QVERIFY2(QFile(":/data/medicamentos.json").exists(),
                 "medicamentos.json deve existir como recurso");
    }

    // Reproduz o defeito real do líder: um siglas.json LEGADO corrompido em
    // ~/.local/share (salvo com cerca markdown ```json) persistia porque a cópia
    // antiga só rodava quando o destino faltava. A auto-cura recopia o recurso
    // embarcado por cima do arquivo inválido.
    //
    // arrange: grava lixo no destino / act: constrói o gerenciador / assert: virou
    //          JSON array válido (456 siglas do recurso).
    void tdd_autoCuraSiglasCorrompido() {
        QStandardPaths::setTestModeEnabled(true);
        const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(base);
        const QString alvo = base + "/siglas.json";

        QFile lixo(alvo);
        QVERIFY(lixo.open(QIODevice::WriteOnly | QIODevice::Truncate));
        lixo.write("```json\n[ {\"chave\": \"AAS\" } "); // cerca + JSON truncado = invalido
        lixo.close();

        GerenciadorDicionario dic; // prepararArquivosLocais() deve auto-curar no ctor

        QFile curado(alvo);
        QVERIFY(curado.open(QIODevice::ReadOnly));
        const QJsonDocument doc = QJsonDocument::fromJson(curado.readAll());
        curado.close();
        QVERIFY2(doc.isArray(), "siglas.json corrompido deveria ter sido recopiado do recurso");
        QVERIFY2(!doc.array().isEmpty(), "siglas.json curado nao pode ficar vazio");

        QFile::remove(alvo);
        QFile::remove(base + "/medicamentos.json");
        QStandardPaths::setTestModeEnabled(false);
    }
};

QTEST_MAIN(TestThemeRecursos)
#include "test_theme_recursos.moc"
