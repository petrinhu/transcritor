#include <QtTest>
#include "utils/criptografia.hpp"
#include "utils/formatador_markdown.hpp"
#include <QTemporaryFile>

class TestUtils : public QObject {
    Q_OBJECT

private slots:
    void testCriptografiaTexto() {
        Criptografia cripto;
        QString original = "Texto ultra secreto médico 123";
        
        QByteArray encrypted = cripto.criptografarTexto(original);
        QVERIFY(!encrypted.isEmpty());
        QVERIFY(encrypted != original.toUtf8());
        
        QString decrypted = cripto.descriptografarTexto(encrypted);
        QCOMPARE(decrypted, original);
    }

    void testFormatadorMarkdown() {
        FormatadorMarkdown fmt;
        // Segmento {timestampMs, falante, texto}
        std::vector<IFormatador::Segmento> segmentos = {
            {1000, "0", "Olá, bom dia."},
            {2000, "1", "Bom dia, doutor."}
        };
        
        QString resultado = fmt.formatar(segmentos, "Relatório de Teste");
        QVERIFY(resultado.contains("# Relatório de Teste"));
        QVERIFY(resultado.contains("**0**: Olá, bom dia."));
        QVERIFY(resultado.contains("**1**: Bom dia, doutor."));
    }
};

QTEST_MAIN(TestUtils)
#include "test_utils.moc"
