/**
 * @file test_logger.cpp
 * @brief Testes do Logger (ID-151) — bug setFileName, hook de anonimização LGPD.
 *
 * O path do log é redirecionado por TRANSCRITOR_LOG_PATH (setado em
 * initTestCase, ANTES do primeiro Logger::instancia()) para um arquivo
 * temporário — não polui ~/.config. Como Logger é singleton, o anonimizador
 * é resetado para identidade entre testes via init().
 */

#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>
#include <QtTest>

#include "middleware/anonimizador_lgpd.hpp"
#include "utils/logger.hpp"

class TestLogger : public QObject {
    Q_OBJECT

    QTemporaryDir tempDir_;
    QString logPath_;

    QString lerLog() const {
        QFile f(logPath_);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            return {};
        const QString c = QTextStream(&f).readAll();
        f.close();
        return c;
    }

    void limparLog() const {
        QFile f(logPath_);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.close();
    }

private slots:
    void initTestCase() {
        QVERIFY(tempDir_.isValid());
        logPath_ = tempDir_.path() + "/teste.log";
        // Deve ser setado ANTES do primeiro instancia() (ctor lê o env uma vez).
        qputenv("TRANSCRITOR_LOG_PATH", logPath_.toLocal8Bit());
    }

    void init() {
        Logger::instancia().definirAnonimizador(nullptr); // identidade
        limparLog();
    }

    // Bug ID-151: sem setFileName, open() falhava e o arquivo ficava vazio.
    void tdd_setFileNameBugCorrigido_arquivoEscrito() {
        Logger::instancia().info(QStringLiteral("mensagem de teste 123"));
        const QString conteudo = lerLog();
        QVERIFY2(!conteudo.isEmpty(), "log de arquivo vazio — setFileName não aplicado");
        QVERIFY(conteudo.contains(QStringLiteral("[INFO]")));
        QVERIFY(conteudo.contains(QStringLiteral("mensagem de teste 123")));
    }

    void tdd_niveisDeLogGravamTag() {
        Logger::instancia().warning(QStringLiteral("alerta"));
        Logger::instancia().error(QStringLiteral("erro"));
        const QString c = lerLog();
        QVERIFY(c.contains(QStringLiteral("[WARNING]")));
        QVERIFY(c.contains(QStringLiteral("[ERROR]")));
    }

    void tdd_anonimizadorAplicadoAntesDeEscrever() {
        Logger::instancia().definirAnonimizador([](const QString& s) {
            QString r = s;
            r.replace(QStringLiteral("SEGREDO"), QStringLiteral("[OCULTO]"));
            return r;
        });
        Logger::instancia().info(QStringLiteral("contém SEGREDO aqui"));
        const QString c = lerLog();
        QVERIFY2(!c.contains(QStringLiteral("SEGREDO")),
                 "PII não anonimizada vazou para o arquivo");
        QVERIFY(c.contains(QStringLiteral("[OCULTO]")));
    }

    void tdd_semAnonimizadorEscreveLiteral() {
        Logger::instancia().info(QStringLiteral("texto literal XYZ"));
        QVERIFY(lerLog().contains(QStringLiteral("texto literal XYZ")));
    }

    // ID-211: o log contém PII anonimizada + metadados clínicos; deve ser 0600
    // (somente o dono lê/escreve). Em multiusuário, 0644 vazaria conteúdo para
    // qualquer conta local. setPermissions é reaplicado a cada open() do arquivo.
    void tdd_logFilePermissoesRestritas() {
        Logger::instancia().info(QStringLiteral("linha qualquer para criar o arquivo"));
        const QFile::Permissions perms = QFileInfo(logPath_).permissions();
        QVERIFY2(!(perms & QFileDevice::ReadGroup), "log legível pelo grupo (ID-211)");
        QVERIFY2(!(perms & QFileDevice::WriteGroup), "log gravável pelo grupo (ID-211)");
        QVERIFY2(!(perms & QFileDevice::ReadOther), "log legível por outros (ID-211)");
        QVERIFY2(!(perms & QFileDevice::WriteOther), "log gravável por outros (ID-211)");
        // E mantém o acesso do dono (não pode ter zerado as permissões).
        QVERIFY2(perms & QFileDevice::ReadOwner, "dono perdeu leitura do log (ID-211)");
        QVERIFY2(perms & QFileDevice::WriteOwner, "dono perdeu escrita do log (ID-211)");
    }

    // Integração com o MascaradorPII real (mesmo wiring do main.cpp).
    void tdd_integracaoMascaradorPII_mascaraCPF() {
        Logger::instancia().definirAnonimizador([](const QString& s) {
            static MascaradorPII anon;
            return anon.anonimizar(s);
        });
        Logger::instancia().info(QStringLiteral("paciente CPF 123.456.789-09"));
        const QString c = lerLog();
        QVERIFY2(!c.contains(QStringLiteral("123.456.789-09")), "CPF vazou em claro no log");
    }
};

QTEST_MAIN(TestLogger)
#include "test_logger.moc"
