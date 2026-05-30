/**
 * @file test_segmento_transcricao.cpp
 * @brief ATDD + TDD — ID-15: SegmentoTranscricao como data model central
 *
 * Critérios de Aceitação:
 *   1. SegmentoTranscricao é acessível via include da camada Foundation.
 *   2. Foundation::novaTranscricao emite SegmentoTranscricao com ts_ms, falante_id e texto.
 *   3. toDisplayString retorna formato [ddmmyyyy - hh:mm:ss.d - utc±x] - [nome]: texto
 */

#include <QtTest>
#include <QDateTime>
#include <QTimeZone>
#include "foundation/segmento_transcricao.hpp"
#include "foundation/foundation.hpp"
#include "foundation/IQObjectAdapter.hpp"
#include "foundation/IMotorTranscricao.hpp"
#include "foundation/IMotorDiarizacao.hpp"
#include "foundation/IAudioCaptura.hpp"
#include "foundation/ICriptografia.hpp"

// ── Mocks ─────────────────────────────────────────────────────────────────────

class MockMotorTranscricao : public IMotorTranscricao {
public:
    bool carregarModelo(const QString&) override { return true; }
    bool modeloCarregado() const override { return true; }
    std::optional<ResultadoTranscricao> transcrever(
        const std::vector<float>&, const QString&) override
    {
        return ResultadoTranscricao{"transcrição teste", 0.85f};
    }
    void definirPromptInicial(const QString&) override {}
    QString backendAtivo() const override { return "Mock"; }
};

class MockAudioCaptura : public QObject, public IAudioCaptura, public IQObjectAdapter {
    Q_OBJECT
public:
    explicit MockAudioCaptura(QObject* parent = nullptr) : QObject(parent) {}
    bool iniciar(const QString&) override { return true; }
    void parar() override {}
    bool estaCapturando() const override { return false; }
    void pausar() override {}
    void retomar() override {}
    QObject* asQObject() override { return this; }
signals:
    void amostrasProntas(const std::vector<int16_t>& dados);
};

class MockMotorDiarizacao : public IMotorDiarizacao {
public:
    bool inicializar() override { return true; }
    std::vector<float> extrairEmbedding(const std::vector<float>&) override { return {}; }
    float compararEmbeddings(const std::vector<float>&, const std::vector<float>&) override { return 0.0f; }
    void registrarMedico(const std::vector<float>&) override {}
    QString identificarFalante(const std::vector<float>&) override { return "MEDICO"; }
};

class MockCriptografia : public ICriptografia {
public:
    void setChaveMestre(const QString&) override {}
    std::expected<QByteArray, ErroCripto> criptografarTexto(const QString&) override { return QByteArray{}; }
    std::expected<QString, ErroCripto> descriptografarTexto(const QByteArray&) override { return QString{}; }
    std::expected<void, ErroCripto> criptografarArquivo(const QString&, const QString&) override { return {}; }
    std::expected<QByteArray, ErroCripto> descriptografarArquivo(const QString&) override { return QByteArray{}; }
};

// ── Suite ATDD + TDD ──────────────────────────────────────────────────────────

class TestSegmentoTranscricao : public QObject {
    Q_OBJECT

private slots:

    // ── ATDD ──────────────────────────────────────────────────────────────────

    /**
     * @brief ATDD ID-15 — SegmentoTranscricao existe e é acessível em Foundation.
     *
     * Critério: o tipo compila com include de foundation/segmento_transcricao.hpp
     * e pode ser instanciado com os três campos centrais.
     */
    void atdd_SegmentoTranscricaoExisteEmFoundation() {
        SegmentoTranscricao seg;
        seg.ts_ms      = 1000LL;
        seg.falante_id = "MEDICO";
        seg.texto      = "Pressão arterial 120x80.";
        seg.confianca  = 0.9f;

        QCOMPARE(seg.ts_ms,      1000LL);
        QCOMPARE(seg.falante_id, QString("MEDICO"));
        QCOMPARE(seg.texto,      QString("Pressão arterial 120x80."));
        QVERIFY(seg.confianca > 0.0f);
    }

    /**
     * @brief ATDD ID-15 — Foundation::novaTranscricao transporta SegmentoTranscricao.
     *
     * Critério: ao conectar o sinal, o slot recebe um SegmentoTranscricao com
     * falante_id e texto preenchidos (não vazios).
     * O teste dispara o sinal diretamente via emit para verificar a assinatura.
     */
    void atdd_FoundationSinalTransportaSegmento() {
        auto mockMotor = std::make_unique<MockMotorTranscricao>();
        auto mockDiar  = std::make_unique<MockMotorDiarizacao>();
        auto mockCap   = std::make_unique<MockAudioCaptura>();
        auto mockCripto = std::make_unique<MockCriptografia>();

        Foundation foundation(
            std::move(mockMotor),
            std::move(mockDiar),
            std::move(mockCap),
            std::move(mockCripto));
        QVERIFY(foundation.inicializar());

        SegmentoTranscricao recebido;
        bool sinalEmitido = false;

        connect(&foundation, &Foundation::novaTranscricao,
                this, [&](const SegmentoTranscricao& seg) {
            recebido = seg;
            sinalEmitido = true;
        });

        // Emite sinal com segmento simulado
        SegmentoTranscricao seg;
        seg.ts_ms      = QDateTime::currentMSecsSinceEpoch();
        seg.falante_id = "MEDICO";
        seg.texto      = "Texto da consulta.";
        seg.confianca  = 0.8f;
        emit foundation.novaTranscricao(seg);

        QVERIFY2(sinalEmitido,       "Sinal novaTranscricao deve ser emitido");
        QVERIFY2(!recebido.falante_id.isEmpty(), "falante_id não pode ser vazio");
        QVERIFY2(!recebido.texto.isEmpty(),      "texto não pode ser vazio");
        QVERIFY2(recebido.ts_ms > 0,             "ts_ms deve ser timestamp válido");
    }

    // ── TDD — Construção ───────────────────────────────────────────────────────

    void testConstrucaoDefault() {
        SegmentoTranscricao seg;
        QCOMPARE(seg.ts_ms,     0LL);
        QVERIFY(seg.falante_id.isEmpty());
        QVERIFY(seg.texto.isEmpty());
        QCOMPARE(seg.confianca, 0.0f);
    }

    void testCamposIndependentes() {
        SegmentoTranscricao a, b;
        a.ts_ms      = 500LL;
        a.falante_id = "PACIENTE_1";
        a.texto      = "Dói aqui.";
        a.confianca  = 0.75f;

        // b permanece default — sem vazamento de estado entre instâncias
        QCOMPARE(b.ts_ms,     0LL);
        QVERIFY(b.falante_id.isEmpty());
    }

    // ── TDD — Igualdade ────────────────────────────────────────────────────────

    void testIgualdade() {
        SegmentoTranscricao a, b;
        a.ts_ms      = 1000LL;
        a.falante_id = "MEDICO";
        a.texto      = "Ok.";
        a.confianca  = 1.0f;

        b = a;
        QVERIFY(a == b);
    }

    void testDesigualdadePorTexto() {
        SegmentoTranscricao a, b;
        a.ts_ms = b.ts_ms = 1000LL;
        a.falante_id = b.falante_id = "MEDICO";
        a.texto = "Ok.";
        b.texto = "Diferente.";
        a.confianca = b.confianca = 1.0f;

        QVERIFY(!(a == b));
    }

    void testDesigualdadePorFalante() {
        SegmentoTranscricao a, b;
        a.ts_ms = b.ts_ms = 1000LL;
        a.texto = b.texto = "texto";
        a.confianca = b.confianca = 0.5f;
        a.falante_id = "MEDICO";
        b.falante_id = "PACIENTE_1";

        QVERIFY(!(a == b));
    }

    // ── TDD — toDisplayString ─────────────────────────────────────────────────

    /**
     * Verifica o formato: [ddmmyyyy - hh:mm:ss.d - utc±x] - [nome]: texto
     */
    void testToDisplayStringContemNomeETexto() {
        SegmentoTranscricao seg;
        seg.ts_ms      = QDateTime::currentMSecsSinceEpoch();
        seg.falante_id = "MEDICO";
        seg.texto      = "Diagnóstico preliminar.";
        seg.confianca  = 0.9f;

        QString display = seg.toDisplayString("Dr. Petrus");

        QVERIFY2(display.contains("Dr. Petrus"),
                 "Nome display deve aparecer no resultado");
        QVERIFY2(display.contains("Diagnóstico preliminar."),
                 "Texto deve aparecer no resultado");
    }

    void testToDisplayStringContemBrackets() {
        SegmentoTranscricao seg;
        seg.ts_ms  = QDateTime::currentMSecsSinceEpoch();
        seg.texto  = "Teste.";

        QString display = seg.toDisplayString("médico");

        QVERIFY2(display.startsWith("["),
                 "Deve iniciar com '['");
        QVERIFY2(display.contains("] - ["),
                 "Deve conter '] - [' separando timestamp de nome");
        QVERIFY2(display.contains("]: "),
                 "Deve conter ']: ' separando nome de texto");
    }

    void testToDisplayStringContemUtc() {
        SegmentoTranscricao seg;
        seg.ts_ms = QDateTime::currentMSecsSinceEpoch();
        seg.texto = "x";

        QString display = seg.toDisplayString("x");

        QVERIFY2(display.contains("utc"),
                 "Deve conter indicador de fuso 'utc'");
    }

    /**
     * Testa com timestamp UTC conhecido: 2026-01-01T00:00:00.000Z
     * A data deve aparecer como "01012026" e hora "00:00:00.0" em UTC.
     */
    void testToDisplayStringTimestampConhecidoUTC() {
        // 2026-01-01 00:00:00.000 UTC
        QDateTime dt = QDateTime(QDate(2026, 1, 1), QTime(0, 0, 0, 0), QTimeZone::utc());
        int64_t ts_ms = dt.toMSecsSinceEpoch();

        SegmentoTranscricao seg;
        seg.ts_ms  = ts_ms;
        seg.texto  = "teste";

        // Converter para local para calcular o esperado
        QDateTime local = QDateTime::fromMSecsSinceEpoch(ts_ms, QTimeZone::systemTimeZone());
        QString dataEsperada = local.toString("ddMMyyyy");
        QString horaEsperada = local.toString("HH:mm:ss");

        QString display = seg.toDisplayString("nome");

        QVERIFY2(display.contains(dataEsperada),
                 qPrintable(QString("Data %1 deve aparecer em: %2").arg(dataEsperada, display)));
        QVERIFY2(display.contains(horaEsperada),
                 qPrintable(QString("Hora %1 deve aparecer em: %2").arg(horaEsperada, display)));
    }

    void testToDisplayStringDecisegundo() {
        // ts_ms com 700ms → decisegundo 7
        QDateTime dt = QDateTime(QDate(2026, 4, 4), QTime(10, 30, 45, 700),
                                 QTimeZone::systemTimeZone());
        SegmentoTranscricao seg;
        seg.ts_ms = dt.toMSecsSinceEpoch();
        seg.texto = "dec";

        QString display = seg.toDisplayString("x");

        // O formato HH:mm:ss.d deve conter ".7" para 700ms
        QVERIFY2(display.contains(".7"),
                 qPrintable(QString("Decisegundo 7 deve aparecer em: %1").arg(display)));
    }
};

QTEST_MAIN(TestSegmentoTranscricao)
#include "test_segmento_transcricao.moc"
