/**
 * @file test_analisador_sidecar.cpp
 * @brief Suíte do adapter AnalisadorSidecar (W-M2 T8, IAnalisadorPosSessao via QProcess).
 *
 * Cobre o ciclo de vida do subprocesso sidecar via scripts fake em
 * tests/fixtures/sidecar_fakes/ (nenhuma dependência de Python/whisperX real):
 * caso feliz, erro tipado do contrato, saída inválida, timeout (trava), crash
 * sem stdout, ausência de comando/binário, e prova de que os params trafegam
 * por STDIN (não argv/env).
 *
 * Espera assíncrona: conecta lambdas diretas nos sinais da porta (não
 * QSignalSpy) — captura tipada via C++ puro, sem depender de registro de
 * QMetaType para o enum ErroSidecar (que não tem Q_DECLARE_METATYPE, cf.
 * erros_sidecar.hpp). QEventLoop + QTimer de guarda cobre os casos assíncronos;
 * os casos de disponivel()==false emitem SÍNCRONO dentro de analisar(), sem
 * precisar de event loop.
 */

#include "backend/analisador_sidecar.hpp"
#include <QCoreApplication>
#include <QEventLoop>
#include <QStandardPaths>
#include <QTimer>
#include <QtTest>

namespace {

QString fixturesDirFakes() {
    const QString testsDir = QString(__FILE__).section('/', 0, -2); // .../tests
    return testsDir + "/fixtures/sidecar_fakes";
}

// Fixture REAL do contrato, compartilhada com o sidecar Python — mesmo padrão
// de test_parser_sidecar.cpp::fixturesDirContrato().
QString fixtureContratoExemplo() {
    const QString testsDir = QString(__FILE__).section('/', 0, -2); // .../tests
    return testsDir + "/../sidecar/tests/fixtures/sidecar_saida_exemplo.json";
}

ParamsAnalise paramsBasicos() {
    ParamsAnalise p;
    p.wavPath = "/tmp/sessao.wav";
    p.minFalantes = 2;
    p.maxFalantes = 4;
    p.device = "auto";
    return p;
}

/// Resultado de uma espera assíncrona por um dos dois sinais terminais da porta.
struct Espera {
    bool concluiu = false;
    bool falhou = false;
    ResultadoSidecar resultado;
    ErroSidecar erro = ErroSidecar::SidecarAusente; // placeholder até falhou==true
};

/// Roda o event loop até analiseConcluida OU analiseFalhou chegar, ou o timeout
/// de guarda do TESTE (não confundir com o timeout de guarda do adapter) vencer.
Espera aguardar(AnalisadorSidecar& analisador, int timeoutMs) {
    Espera r;
    QEventLoop loop;
    const QMetaObject::Connection cOk =
        QObject::connect(&analisador, &IAnalisadorPosSessao::analiseConcluida, &loop,
                         [&](const ResultadoSidecar& res) {
                             r.concluiu = true;
                             r.resultado = res;
                             loop.quit();
                         });
    const QMetaObject::Connection cErro = QObject::connect(
        &analisador, &IAnalisadorPosSessao::analiseFalhou, &loop, [&](ErroSidecar e) {
            r.falhou = true;
            r.erro = e;
            loop.quit();
        });
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    loop.exec();
    QObject::disconnect(cOk);
    QObject::disconnect(cErro);
    return r;
}

} // namespace

class TestAnalisadorSidecar : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
        // Isola QSettings num sandbox de teste — o caso "env ausente" depende de
        // NENHUM comando persistido de uma execução anterior/real do usuário.
        QStandardPaths::setTestModeEnabled(true);
    }

    void init() {
        qunsetenv("TRANSCRITOR_SIDECAR_CMD");
        qunsetenv("FAKE_FIXTURE");
    }

    void cleanup() {
        qunsetenv("TRANSCRITOR_SIDECAR_CMD");
        qunsetenv("FAKE_FIXTURE");
    }

    // ─── Caso feliz ───────────────────────────────────────────────────────────

    void tdd_okEmiteAnaliseConcluida() {
        qputenv("TRANSCRITOR_SIDECAR_CMD", (fixturesDirFakes() + "/ok.sh").toUtf8());
        qputenv("FAKE_FIXTURE", fixtureContratoExemplo().toUtf8());

        AnalisadorSidecar analisador;
        QVERIFY2(analisador.disponivel(), "ok.sh deve resolver como disponível");

        analisador.analisar(paramsBasicos());
        const Espera r = aguardar(analisador, 3000);

        QVERIFY2(r.concluiu, "ok.sh deveria emitir analiseConcluida em 3s");
        QVERIFY2(!r.falhou, "não deveria emitir analiseFalhou no caso feliz");
        QCOMPARE(r.resultado.duracao_audio_ms, static_cast<qint64>(10000));
        QVERIFY(!r.resultado.segmentos.isEmpty());
        QVERIFY(r.resultado.mapaFalantes.contains("pessoa_0"));
    }

    // ─── Erro tipado do contrato (ok:false, erro.codigo) ────────────────────────

    void tdd_erroTipadoEmiteAnaliseFalhouSemGpu() {
        qputenv("TRANSCRITOR_SIDECAR_CMD", (fixturesDirFakes() + "/erro_tipado.sh").toUtf8());

        AnalisadorSidecar analisador;
        analisador.analisar(paramsBasicos());
        const Espera r = aguardar(analisador, 3000);

        QVERIFY2(r.falhou, "erro_tipado.sh deveria emitir analiseFalhou");
        QVERIFY2(!r.concluiu, "não deveria emitir analiseConcluida quando ok:false");
        QCOMPARE(r.erro, ErroSidecar::SemGpu);
    }

    // ─── Saída não-JSON ──────────────────────────────────────────────────────

    void tdd_lixoEmiteAnaliseFalhouSaidaInvalida() {
        qputenv("TRANSCRITOR_SIDECAR_CMD", (fixturesDirFakes() + "/lixo.sh").toUtf8());

        AnalisadorSidecar analisador;
        analisador.analisar(paramsBasicos());
        const Espera r = aguardar(analisador, 3000);

        QVERIFY2(r.falhou, "lixo.sh deveria emitir analiseFalhou");
        QCOMPARE(r.erro, ErroSidecar::SaidaInvalida);
    }

    // ─── Timeout de guarda ───────────────────────────────────────────────────

    void tdd_travaEmiteAnaliseFalhouTimeout() {
        qputenv("TRANSCRITOR_SIDECAR_CMD", (fixturesDirFakes() + "/trava.sh").toUtf8());

        AnalisadorSidecar analisador;
        analisador.setTimeoutParaTeste(300); // não esperar os 120s de produção

        analisador.analisar(paramsBasicos());
        const Espera r = aguardar(analisador, 2000);

        QVERIFY2(r.falhou, "trava.sh deveria estourar o timeout de guarda em ~2s");
        QCOMPARE(r.erro, ErroSidecar::Timeout);
    }

    // ─── Crash sem stdout ────────────────────────────────────────────────────

    void tdd_crashEmiteAnaliseFalhouCrash() {
        qputenv("TRANSCRITOR_SIDECAR_CMD", (fixturesDirFakes() + "/crash.sh").toUtf8());

        AnalisadorSidecar analisador;
        analisador.analisar(paramsBasicos());
        const Espera r = aguardar(analisador, 3000);

        QVERIFY2(r.falhou, "crash.sh deveria emitir analiseFalhou");
        QCOMPARE(r.erro, ErroSidecar::Crash);
    }

    // ─── Comando ausente / binário inexistente (emissão SÍNCRONA) ───────────────

    void tdd_envAusenteDisponivelFalseEAnalisarEmiteSidecarAusente() {
        // Nem env nem QSettings apontam um comando -> não resolve nada.
        AnalisadorSidecar analisador;
        QVERIFY2(!analisador.disponivel(), "sem comando configurado, disponivel() deve ser false");

        bool falhouChamado = false;
        ErroSidecar erroCapturado = ErroSidecar::Crash; // sentinela != esperado
        connect(&analisador, &IAnalisadorPosSessao::analiseFalhou, &analisador, [&](ErroSidecar e) {
            falhouChamado = true;
            erroCapturado = e;
        });

        analisador.analisar(paramsBasicos());

        QVERIFY2(falhouChamado, "analisar() deve emitir analiseFalhou de imediato, sem crashar");
        QCOMPARE(erroCapturado, ErroSidecar::SidecarAusente);
    }

    void tdd_binarioInexistenteDisponivelFalseEAnalisarEmiteSidecarAusente() {
        qputenv("TRANSCRITOR_SIDECAR_CMD",
                (fixturesDirFakes() + "/nao_existe_de_verdade.sh").toUtf8());

        AnalisadorSidecar analisador;
        QVERIFY2(!analisador.disponivel(), "binário inexistente -> disponivel() false");

        bool falhouChamado = false;
        ErroSidecar erroCapturado = ErroSidecar::Crash;
        connect(&analisador, &IAnalisadorPosSessao::analiseFalhou, &analisador, [&](ErroSidecar e) {
            falhouChamado = true;
            erroCapturado = e;
        });

        analisador.analisar(paramsBasicos());

        QVERIFY2(falhouChamado, "analisar() deve emitir analiseFalhou de imediato, sem crashar");
        QCOMPARE(erroCapturado, ErroSidecar::SidecarAusente);
    }

    // ─── Prova de transporte por STDIN ───────────────────────────────────────

    void tdd_leStdinProvaTransporteViaStdin() {
        qputenv("TRANSCRITOR_SIDECAR_CMD", (fixturesDirFakes() + "/le_stdin.sh").toUtf8());
        qputenv("FAKE_FIXTURE", fixtureContratoExemplo().toUtf8());

        AnalisadorSidecar analisador;
        analisador.analisar(paramsBasicos());
        const Espera r = aguardar(analisador, 3000);

        QVERIFY2(r.concluiu, "le_stdin.sh só ecoa a fixture se achar "
                             "versao_contrato+wav no STDIN — prova que os params "
                             "trafegam por lá, não por argv/env");
        QVERIFY2(!r.falhou, "não deveria falhar quando o STDIN está correto");
    }
};

QTEST_GUILESS_MAIN(TestAnalisadorSidecar)
#include "test_analisador_sidecar.moc"
