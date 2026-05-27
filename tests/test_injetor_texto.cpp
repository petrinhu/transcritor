/**
 * @file test_injetor_texto.cpp
 * @brief Testes do InjetorTexto (ID-40) — guardas e robustez.
 *
 * `disponivel()` depende do ambiente: true sob uma sessão KWin/Wayland com
 * FakeInput exportado, false em CI headless. Por isso os testes NÃO fixam um
 * valor para `disponivel()`. Quando o backend está vivo, a injeção de texto
 * digitaria Ctrl+V na janela ativa e mexeria no clipboard real — efeito
 * colateral inaceitável num teste automatizado —, então esses casos usam
 * QSKIP. A colagem real é validada manualmente.
 */

#include <QtTest>
#include "middleware/injetor_texto.hpp"

class TestInjetorTexto : public QObject {
    Q_OBJECT

private slots:
    void tdd_construtorEstavel() {
        InjetorTexto injetor;  // não pode crashar, com ou sem FakeInput
        QVERIFY(true);
    }

    void tdd_disponivelEhIdempotente() {
        InjetorTexto injetor;
        // Valor depende do ambiente; só garantimos consulta estável/consistente.
        const bool a = injetor.disponivel();
        const bool b = injetor.disponivel();
        QCOMPARE(a, b);
    }

    void tdd_textoVazioEhNoOp() {
        InjetorTexto injetor;
        // isEmpty() é checado antes de qualquer DBus/clipboard → sempre seguro.
        injetor.injetarTexto(QString());
        injetor.injetarTexto(QStringLiteral(""));
        QVERIFY(true);
    }

    void tdd_injecaoSemBackendEhNoOp() {
        InjetorTexto injetor;
        if (injetor.disponivel())
            QSKIP("FakeInput vivo: injeção real digitaria/poluiria clipboard — pulado.");
        // Backend ausente: retorna cedo com warning, sem efeito colateral.
        injetor.injetarTexto(QStringLiteral("Paciente com diagnóstico de hipertensão."));
        QVERIFY(true);
    }
};

QTEST_MAIN(TestInjetorTexto)
#include "test_injetor_texto.moc"
