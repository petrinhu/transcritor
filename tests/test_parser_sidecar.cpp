/**
 * @file test_parser_sidecar.cpp
 * @brief Suíte do parsearSaidaSidecar (W-M2 Lane A, contrato JSON v1 §0.3).
 *
 * Cobre o caso feliz contra a fixture REAL do contrato (sidecar/tests/fixtures/
 * sidecar_saida_exemplo.json — gabarito compartilhado com o lado Python, cf.
 * sidecar/tests/test_fixture_exemplo.py) e os caminhos de erro: os 7 códigos
 * de CODIGOS_ERRO (contrato.py), versão de contrato divergente, bytes que não
 * parseiam, campo obrigatório ausente e intervalo temporal inconsistente.
 *
 * Puro (sem I/O externo além de ler a fixture, sem GPU/modelo) — roda headless
 * em qualquer CI.
 */

#include "backend/parser_saida_sidecar.hpp"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QtTest>

namespace {

// Diretório das fixtures do CONTRATO (compartilhadas com o sidecar Python),
// resolvido relativo ao SOURCE deste teste — mesmo padrão de
// test_embeddings_fbank.cpp / test_gerenciador_dicionario.cpp. __FILE__ =
// .../tests/test_parser_sidecar.cpp → section(0,-2) corta o nome do arquivo,
// sobrando .../tests; sobe um nível até sidecar/tests/fixtures.
QString fixturesDirContrato() {
    const QString testsDir = QString(__FILE__).section('/', 0, -2); // .../tests
    return testsDir + "/../sidecar/tests/fixtures";
}

// Segmento/palavra mínimo válido — ponto de partida das mutações dos testes
// de erro (evita repetir os mesmos 5 campos em cada caso negativo).
QJsonObject segmentoValido(qint64 inicioMs, qint64 fimMs) {
    QJsonObject o;
    o["inicio_ms"] = inicioMs;
    o["fim_ms"] = fimMs;
    o["texto"] = QStringLiteral("oi");
    o["falante"] = QStringLiteral("pessoa_0");
    o["overlap"] = false;
    return o;
}

// Payload ok:true mínimo, válido em todos os campos obrigatórios — cada teste
// de erro parte daqui e quebra exatamente UM aspecto.
QJsonObject payloadOkMinimo() {
    QJsonObject raiz;
    raiz["versao_contrato"] = 1;
    raiz["ok"] = true;
    raiz["modo"] = QStringLiteral("diarize");
    raiz["duracao_audio_ms"] = 1000;
    raiz["palavras"] = QJsonArray{};
    raiz["segmentos"] = QJsonArray{segmentoValido(0, 500)};
    raiz["turnos_overlap"] = QJsonArray{};

    QJsonObject infoFalante;
    infoFalante["rotulo_sugerido"] = QStringLiteral("pessoa_0");
    infoFalante["similaridade_medico"] = 0.1;
    QJsonObject mapaFalantes;
    mapaFalantes["pessoa_0"] = infoFalante;
    raiz["mapa_falantes"] = mapaFalantes;

    return raiz;
}

QByteArray toBytes(const QJsonObject& o) {
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

// Payload ok:true de enroll mínimo, válido em todos os campos obrigatórios —
// cada teste de erro parte daqui e quebra exatamente UM aspecto (mesmo
// padrão de payloadOkMinimo, para o modo "enroll").
QJsonObject payloadEnrollOkMinimo() {
    QJsonObject raiz;
    raiz["versao_contrato"] = 1;
    raiz["ok"] = true;
    raiz["modo"] = QStringLiteral("enroll");
    raiz["embedding"] = QJsonArray{0.1, 0.2, 0.3};
    raiz["dim"] = 3;
    raiz["modelo_embedding"] = QStringLiteral("pyannote-community-1-exemplo");
    return raiz;
}

} // namespace

class TestParserSidecar : public QObject {
    Q_OBJECT

private slots:

    void tdd_parseiaFixtureRealComSucesso() {
        QFile f(fixturesDirContrato() + "/sidecar_saida_exemplo.json");
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable("fixture ausente: " + f.fileName()));
        const QByteArray json = f.readAll();
        f.close();

        auto resultado = parsearSaidaSidecar(json);
        QVERIFY2(resultado.has_value(), "fixture real do contrato deveria parsear sem erro");

        const ResultadoSidecar& r = resultado.value();
        QCOMPARE(r.duracao_audio_ms, qint64(10000));
        QCOMPARE(r.palavras.size(), 20);
        QCOMPARE(r.segmentos.size(), 4);
        QCOMPARE(r.turnosOverlap.size(), 1);
        QCOMPARE(r.mapaFalantes.size(), 2);

        // Primeira palavra: "bom", pessoa_0, [0,300]ms, sem overlap.
        QCOMPARE(r.palavras.first().texto, QStringLiteral("bom"));
        QCOMPARE(r.palavras.first().falante, QStringLiteral("pessoa_0"));
        QCOMPARE(r.palavras.first().inicio_ms, qint64(0));
        QCOMPARE(r.palavras.first().fim_ms, qint64(300));
        QVERIFY(!r.palavras.first().overlap);

        // Palavra "obrigada" (índice 7) cai numa janela de overlap.
        QCOMPARE(r.palavras[7].texto, QStringLiteral("obrigada"));
        QVERIFY(r.palavras[7].overlap);

        // Segmento 1 ("bom dia doutor, obrigada") tem overlap=true.
        QCOMPARE(r.segmentos[1].falante, QStringLiteral("pessoa_1"));
        QVERIFY(r.segmentos[1].overlap);

        // Turno de overlap: [4900,5200]ms com pessoa_0 + pessoa_1.
        QCOMPARE(r.turnosOverlap.first().inicio_ms, qint64(4900));
        QCOMPARE(r.turnosOverlap.first().fim_ms, qint64(5200));
        QCOMPARE(r.turnosOverlap.first().falantes.size(), 2);
        QVERIFY(r.turnosOverlap.first().falantes.contains(QStringLiteral("pessoa_0")));
        QVERIFY(r.turnosOverlap.first().falantes.contains(QStringLiteral("pessoa_1")));

        // Mapa de falantes: pessoa_0 reconciliado como MEDICO.
        QVERIFY(r.mapaFalantes.contains(QStringLiteral("pessoa_0")));
        QCOMPARE(r.mapaFalantes[QStringLiteral("pessoa_0")].rotulo_sugerido,
                 QStringLiteral("MEDICO"));
        QCOMPARE(r.mapaFalantes[QStringLiteral("pessoa_0")].similaridade_medico, 0.88f);
        QCOMPARE(r.mapaFalantes[QStringLiteral("pessoa_1")].rotulo_sugerido,
                 QStringLiteral("pessoa_1"));
    }

    // Data-driven (convenção do projeto: _data() alimenta o slot de mesmo nome,
    // ID-162) — os 7 códigos de CODIGOS_ERRO (contrato.py) mapeados 1:1.
    void tdd_mapeiaCodigoDeErroDoContrato_data() {
        QTest::addColumn<QString>("codigo");
        // enum class puro (sem Q_ENUM/Q_DECLARE_METATYPE) não é coluna válida
        // de QTest::addColumn; carrega o subjacente e reconverte no slot —
        // QCOMPARE compara sempre ErroSidecar-com-ErroSidecar (padrão do
        // projeto, cf. QCOMPARE(r.error(), ErroModelo::X) em test_backend.cpp).
        QTest::addColumn<int>("esperadoSubjacente");

        QTest::newRow("params_invalidos")
            << QStringLiteral("PARAMS_INVALIDOS") << static_cast<int>(ErroSidecar::ParamsInvalidos);
        QTest::newRow("wav_ausente")
            << QStringLiteral("WAV_AUSENTE") << static_cast<int>(ErroSidecar::WavAusente);
        QTest::newRow("wav_invalido")
            << QStringLiteral("WAV_INVALIDO") << static_cast<int>(ErroSidecar::WavInvalido);
        QTest::newRow("modelo_ausente")
            << QStringLiteral("MODELO_AUSENTE") << static_cast<int>(ErroSidecar::ModeloAusente);
        QTest::newRow("sem_gpu") << QStringLiteral("SEM_GPU")
                                 << static_cast<int>(ErroSidecar::SemGpu);
        QTest::newRow("falha_inferencia")
            << QStringLiteral("FALHA_INFERENCIA") << static_cast<int>(ErroSidecar::FalhaInferencia);
        // erro.codigo == VERSAO_CONTRATO é distinto do mismatch de topo (o
        // sidecar sempre ecoa versao_contrato:1 na própria resposta, mesmo
        // reportando que os PARAMS recebidos do C++ tinham versão errada).
        QTest::newRow("versao_contrato_no_erro")
            << QStringLiteral("VERSAO_CONTRATO") << static_cast<int>(ErroSidecar::VersaoContrato);
    }

    void tdd_mapeiaCodigoDeErroDoContrato() {
        QFETCH(QString, codigo);
        QFETCH(int, esperadoSubjacente);
        const auto esperado = static_cast<ErroSidecar>(esperadoSubjacente);

        QJsonObject erro;
        erro["codigo"] = codigo;
        erro["mensagem"] = QStringLiteral("mensagem de teste");
        erro["fase"] = QStringLiteral("inferencia");

        QJsonObject raiz;
        raiz["versao_contrato"] = 1;
        raiz["ok"] = false;
        raiz["modo"] = QStringLiteral("diarize");
        raiz["erro"] = erro;

        auto resultado = parsearSaidaSidecar(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), esperado);
    }

    void tdd_codigoDeErroDesconhecidoEhSaidaInvalida() {
        QJsonObject erro;
        erro["codigo"] = QStringLiteral("CODIGO_QUE_NAO_EXISTE_NO_CONTRATO");
        erro["mensagem"] = QStringLiteral("x");
        erro["fase"] = QStringLiteral("y");

        QJsonObject raiz;
        raiz["versao_contrato"] = 1;
        raiz["ok"] = false;
        raiz["erro"] = erro;

        auto resultado = parsearSaidaSidecar(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::SaidaInvalida);
    }

    void tdd_versaoContratoDivergenteEhRejeitada() {
        QJsonObject raiz = payloadOkMinimo();
        raiz["versao_contrato"] = 2;

        auto resultado = parsearSaidaSidecar(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::VersaoContrato);
    }

    void tdd_bytesQueNaoParseiamSaoSaidaInvalida() {
        auto resultado = parsearSaidaSidecar(QByteArrayLiteral("lixo{{"));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::SaidaInvalida);
    }

    void tdd_campoObrigatorioAusenteEhSaidaInvalida() {
        QJsonObject raiz = payloadOkMinimo();
        raiz.remove("segmentos");

        auto resultado = parsearSaidaSidecar(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::SaidaInvalida);
    }

    void tdd_intervaloInvertidoEhSaidaInvalida() {
        QJsonObject raiz = payloadOkMinimo();
        raiz["segmentos"] = QJsonArray{segmentoValido(500, 100)}; // inicio_ms > fim_ms

        auto resultado = parsearSaidaSidecar(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::SaidaInvalida);
    }

    void tdd_intervaloAlemDaDuracaoTotalEhSaidaInvalida() {
        QJsonObject raiz = payloadOkMinimo();                    // duracao_audio_ms = 1000
        raiz["segmentos"] = QJsonArray{segmentoValido(0, 5000)}; // fim_ms > duracao total

        auto resultado = parsearSaidaSidecar(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::SaidaInvalida);
    }

    // --- parsearSaidaEnroll (contrato v1 §0.2) ---------------------------

    void tdd_parseiaFixtureEnrollRealComSucesso() {
        QFile f(fixturesDirContrato() + "/sidecar_saida_enroll_exemplo.json");
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable("fixture ausente: " + f.fileName()));
        const QByteArray json = f.readAll();
        f.close();

        auto resultado = parsearSaidaEnroll(json);
        QVERIFY2(resultado.has_value(), "fixture real de enroll deveria parsear sem erro");

        const PerfilVoz& perfil = resultado.value();
        // dim=8 é PROPOSITAL na fixture (distinto das dims reais de produção
        // 192/256) — se algum código hardcodar uma delas, este teste denuncia.
        QCOMPARE(perfil.dim, 8);
        QCOMPARE(perfil.embedding.size(), 8);
        QCOMPARE(perfil.modeloEmbedding, QStringLiteral("pyannote-community-1-exemplo"));
        QCOMPARE(perfil.embedding.first(), 0.12f);
        QCOMPARE(perfil.embedding.last(), -0.67f);
    }

    void tdd_enrollVersaoContratoDivergenteEhRejeitada() {
        QJsonObject raiz = payloadEnrollOkMinimo();
        raiz["versao_contrato"] = 2;

        auto resultado = parsearSaidaEnroll(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::VersaoContrato);
    }

    void tdd_enrollMapeiaCodigoDeErroDoContrato() {
        QJsonObject erro;
        erro["codigo"] = QStringLiteral("WAV_AUSENTE");
        erro["mensagem"] = QStringLiteral("mensagem de teste");
        erro["fase"] = QStringLiteral("inferencia");

        QJsonObject raiz;
        raiz["versao_contrato"] = 1;
        raiz["ok"] = false;
        raiz["modo"] = QStringLiteral("enroll");
        raiz["erro"] = erro;

        auto resultado = parsearSaidaEnroll(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::WavAusente);
    }

    void tdd_enrollModoDiferenteEhSaidaInvalida() {
        QJsonObject raiz = payloadEnrollOkMinimo();
        raiz["modo"] = QStringLiteral("diarize"); // ok:true mas payload não é de enroll

        auto resultado = parsearSaidaEnroll(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::SaidaInvalida);
    }

    void tdd_enrollEmbeddingAusenteEhSaidaInvalida() {
        QJsonObject raiz = payloadEnrollOkMinimo();
        raiz.remove("embedding");

        auto resultado = parsearSaidaEnroll(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::SaidaInvalida);
    }

    void tdd_enrollEmbeddingVazioEhSaidaInvalida() {
        QJsonObject raiz = payloadEnrollOkMinimo();
        raiz["embedding"] = QJsonArray{};

        auto resultado = parsearSaidaEnroll(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::SaidaInvalida);
    }

    void tdd_enrollDimInconsistenteComEmbeddingEhSaidaInvalida() {
        QJsonObject raiz = payloadEnrollOkMinimo();
        raiz["dim"] = 5; // embedding tem 3 elementos

        auto resultado = parsearSaidaEnroll(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::SaidaInvalida);
    }

    void tdd_enrollDimNaoPositivaEhSaidaInvalida() {
        QJsonObject raiz = payloadEnrollOkMinimo();
        raiz["dim"] = 0;
        raiz["embedding"] = QJsonArray{};

        auto resultado = parsearSaidaEnroll(toBytes(raiz));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::SaidaInvalida);
    }

    void tdd_enrollBytesQueNaoParseiamSaoSaidaInvalida() {
        auto resultado = parsearSaidaEnroll(QByteArrayLiteral("lixo{{"));
        QVERIFY(!resultado.has_value());
        QCOMPARE(resultado.error(), ErroSidecar::SaidaInvalida);
    }
};

QTEST_GUILESS_MAIN(TestParserSidecar)
#include "test_parser_sidecar.moc"
