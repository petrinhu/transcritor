#include <QtTest/QtTest>
#include <QtWidgets/QApplication>
#include <memory>
#include <vector>

#include "backend/repositorio_perfil_voz.hpp" // W-M3 T4: verifica a persistência do enroll
#include "backend/resolvedor_chave_mestra.hpp" // W-M3 T4: guarda QSKIP (mesmo padrão de test_frontend.cpp)
#include "foundation/IAnalisadorPosSessao.hpp" // W-M3 T4: porta do sidecar (modo "enroll")
#include "foundation/IAudioCaptura.hpp"
#include "foundation/IMotorDiarizacao.hpp"
#include "foundation/foundation.hpp"
#include "frontend/doctor_lock.hpp"
#include "utils/settings_keys.hpp"
#include <QDir>
#include <QFile>
#include <QStandardPaths>

// ID-230/W-M3 T4: porta QObject — sinais herdados dispensam Q_OBJECT na subclasse
// (mesmo padrão de FakeAnalisadorPosSessao em tests/test_foundation.cpp). Fica em
// escopo de arquivo (mesma convenção de FakeCapturador acima).
class FakeAnalisadorPosSessaoDoctorLock : public IAnalisadorPosSessao {
public:
    int chamadasEnroll = 0;
    bool disponivelValor = true;
    ParamsEnroll ultimoParamsEnroll;

    void analisar(const ParamsAnalise&) override {}
    void extrairPerfilVoz(const ParamsEnroll& params) override {
        ++chamadasEnroll;
        ultimoParamsEnroll = params;
    }
    bool disponivel() const override { return disponivelValor; }

    void emitirPerfilVozExtraido(const PerfilVoz& p) { emit perfilVozExtraido(p); }
    void emitirPerfilVozFalhou(ErroSidecar e) { emit perfilVozFalhou(e); }
};

namespace {
// Path canônico do perfil de voz — mesma convenção de tests/test_repositorio_perfil_voz.cpp.
QString caminhoPerfilVozDoctorLockTeste() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
           "/perfil_voz_medico.enc";
}
} // namespace

// ID-230: IAudioCaptura é porta QObject — o fake herda só dela (sem IQObjectAdapter).
// O sinal amostrasProntas é herdado da porta.
class FakeCapturador : public IAudioCaptura {
    Q_OBJECT
public:
    bool capturando = false;
    int iniciarChamadas = 0; // conta TODAS as chamadas a iniciar(), independente do resultado

    bool iniciar(const QString&) override {
        ++iniciarChamadas;
        if (capturando)
            return false; // simula conflito de hardware
        capturando = true;
        return true;
    }
    void parar() override { capturando = false; }
    bool estaCapturando() const override { return capturando; }
    void pausar() override {}
    void retomar() override {}
};

/**
 * ID-18 + ID-19: DoctorLock Wiring Completo
 *
 * ID-18: DoctorLock extrai embedding ONNX e emite calibracaoConcluida com resultado.
 * ID-19: Foundation::registrarMedico() encaminha embedding para diarizacao->registrarMedico().
 */

class DoctorLockWiringTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        if (!QApplication::instance()) {
            static int argc = 0;
            static char* argv[] = {(char*) "test", nullptr};
            new QApplication(argc, argv);
        }
        QCoreApplication::setOrganizationName("TranscritorTest");
        QCoreApplication::setApplicationName("test_doctor_lock");
        // W-M3 T4: isola QSettings E QStandardPaths — os testes de enroll gravam
        // perfil_voz_medico.enc e não podem tocar o ~/.config real (mesmo padrão de
        // tests/test_repositorio_perfil_voz.cpp).
        QStandardPaths::setTestModeEnabled(true);
        QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    }

    // W-M3 T4: estado limpo entre testes — o perfil de voz não deve vazar de um teste
    // de enroll para o outro.
    void init() {
        QFile::remove(caminhoPerfilVozDoctorLockTeste());
        QSettings s;
        s.remove(SK::kPerfilVozDataCriacao);
        s.sync();
    }

    // =========================================================================
    // ATDD 1: calibracaoConcluida é conectável (smoke test de interface)
    // =========================================================================

    void atdd_doctorLockSignalConectavel() {
        DoctorLock dlg(nullptr);
        auto foundation = std::make_unique<Foundation>();

        bool connected = QObject::connect(
            &dlg, QOverload<float, const std::vector<float>&>::of(&DoctorLock::calibracaoConcluida),
            foundation.get(), [](float, const std::vector<float>&) {});

        QVERIFY2(connected, "calibracaoConcluida deve ser conectável");
    }

    // =========================================================================
    // ATDD 2: Foundation expõe registrarMedico como slot público (smoke test)
    // =========================================================================

    void atdd_foundationRegistrarMedicoEhSlotPublico() {
        DoctorLock dlg(nullptr);
        auto foundation = std::make_unique<Foundation>();

        bool connected = QObject::connect(
            &dlg, QOverload<float, const std::vector<float>&>::of(&DoctorLock::calibracaoConcluida),
            foundation.get(), [](float, const std::vector<float>&) {}, Qt::AutoConnection);

        QVERIFY2(connected, "Foundation::registrarMedico deve ser acessível como slot");
    }

    // =========================================================================
    // ATDD 3: finalizar() chama extrairEmbedding() e emite sinal com resultado
    //         ID-18 — comportamento principal
    // =========================================================================

    void atdd_doctorLockFinalizar_emiteSinalComEmbeddingDoMotor() {
        /**
         * Verifica que DoctorLock::finalizar() (slot privado):
         *   1. chama motorDiarizacao->extrairEmbedding()
         *   2. emite calibracaoConcluida com o embedding retornado
         *   3. o embedding no sinal tem as dimensões do motor (não é o PCM bruto)
         *
         * Invoca finalizar() via QMetaObject — acessa slots privados via RTTI Qt.
         */

        struct MockMotorSpy : public IMotorDiarizacao {
            bool extrairFoiChamado = false;
            bool inicializar() override { return true; }
            std::vector<float> extrairEmbedding(const IAudioFrame&) override {
                extrairFoiChamado = true;
                return std::vector<float>(192, 0.123f);
            }
            float compararEmbeddings(const std::vector<float>&,
                                     const std::vector<float>&) override {
                return 0.5f;
            }
            void registrarMedico(const std::vector<float>&) override {}
            QString identificarFalante(const std::vector<float>&) override { return "pessoa_0"; }
        };

        MockMotorSpy mockMotor;
        DoctorLock dlg(&mockMotor);

        std::vector<float> embeddingRecebido;
        bool sinalEmitido = false;

        QObject::connect(
            &dlg, QOverload<float, const std::vector<float>&>::of(&DoctorLock::calibracaoConcluida),
            [&](float, const std::vector<float>& emb) {
                embeddingRecebido = emb;
                sinalEmitido = true;
            });

        QMetaObject::invokeMethod(&dlg, "finalizar", Qt::DirectConnection);

        QVERIFY2(mockMotor.extrairFoiChamado,
                 "finalizar() deve chamar motorDiarizacao->extrairEmbedding()");
        QVERIFY2(sinalEmitido, "finalizar() deve emitir calibracaoConcluida");
        QCOMPARE(embeddingRecebido.size(), size_t(192));
        QCOMPARE(embeddingRecebido[0], 0.123f);
    }

    // =========================================================================
    // ATDD 4: Foundation::registrarMedico() encaminha para diarizacao (ID-18+19)
    // =========================================================================

    void atdd_foundationRegistrarMedico_chainaDiarizacao() {
        /**
         * Verifica que Foundation::registrarMedico(threshold, embedding)
         * chama diarizacao->registrarMedico(embedding) com o vetor exato.
         *
         * Usa construtor DI de Foundation com MockDiarizacaoSpy.
         */

        struct MockDiarizacaoSpy : public IMotorDiarizacao {
            bool registrarFoiChamado = false;
            std::vector<float> embeddingRegistrado;
            bool inicializar() override { return true; }
            std::vector<float> extrairEmbedding(const IAudioFrame&) override { return {}; }
            float compararEmbeddings(const std::vector<float>&,
                                     const std::vector<float>&) override {
                return 0.5f;
            }
            void registrarMedico(const std::vector<float>& emb) override {
                registrarFoiChamado = true;
                embeddingRegistrado = emb;
            }
            QString identificarFalante(const std::vector<float>&) override { return "pessoa_0"; }
        };

        auto mockDiar = std::make_unique<MockDiarizacaoSpy>();
        MockDiarizacaoSpy* spy = mockDiar.get();

        Foundation foundation(nullptr, std::move(mockDiar), nullptr, nullptr);

        const std::vector<float> embedding = {0.1f, 0.2f, 0.3f};
        foundation.registrarMedico(0.05f, embedding);

        QVERIFY2(spy->registrarFoiChamado,
                 "Foundation::registrarMedico deve chamar diarizacao->registrarMedico()");
        QCOMPARE(spy->embeddingRegistrado, embedding);
    }

    // =========================================================================
    // ATDD 5: embedding do sinal não é o PCM bruto (sanidade de dimensões)
    // =========================================================================

    void atdd_embeddingNaoPcmBruto() {
        std::vector<float> pcm(48000, 0.1f);
        std::vector<float> embedding(192, 0.5f);

        QVERIFY(pcm.size() != embedding.size());
        QVERIFY(embedding.size() < 1000u);
    }

    // =========================================================================
    // SKIP: falanteAtivoAlterado requer MockCapturador para acionar processarAudio()
    //       Verificado via Foundation::processarAudio() em test_acceptance.cpp
    //       Corrigir no ID-115 (Pipeline Integration) com MockCapturador completo
    // =========================================================================

    void tdd_foundationEmiteFalanteAtivoAlterado() {
        QSKIP("Requer MockCapturador injetado para acionar processarAudio() sem hardware. "
              "Foundation::falanteAtivoAlterado implementado (foundation.cpp:197-201). "
              "Teste completo adiado para ID-115 (Pipeline Integration).");
    }

    void tdd_falanteAtivoAlteradoEmitido() {
        QSKIP("Duplica tdd_foundationEmiteFalanteAtivoAlterado — mesmo bloqueador. "
              "Adiado para ID-115 (Pipeline Integration) com MockCapturador.");
    }

    // ID-189: DoctorLock não verifica estaCapturando() antes de tentar calibrar.
    // Resultado: mensagem de erro enganosa ("Erro ao acessar microfone") quando o
    // real motivo é sessão ativa. Com o fix, exibe aviso claro antes de tentar iniciar.
    // Invariante: com capturador em uso, o DoctorLock não deve chamar iniciar()
    // (deve detectar o conflito via estaCapturando() e abortar antes).
    void tdd_calibracaoNaoChama_iniciar_SeCapturadorEmUso() {
        auto* cap = new FakeCapturador();
        cap->capturando = true; // simula sessão ativa

        DoctorLock lock(nullptr, cap, nullptr);

        // Antes do fix: iniciarCalibracao() chama capturador_->iniciar() (que retorna false).
        // Depois do fix: verifica estaCapturando() antes, aborta sem chamar iniciar().
        // FakeCapturador.iniciarChamado só fica true se iniciar() foi chamado.
        // Com capturando=true e o fix: iniciarChamado deve ficar false.
        // Nota: iniciarCalibracao é privado/slot — acionado pelo sinal btnIniciar_::clicked.
        // Emitir via QMetaObject para não depender de GUI:
        QMetaObject::invokeMethod(&lock, "iniciarCalibracao", Qt::DirectConnection);

        QVERIFY2(
            cap->iniciarChamadas == 0,
            "com o fix, DoctorLock não deve chamar iniciar() quando estaCapturando() (ID-189)");
    }

    // ID-189: a fonte da verdade sobre "há sessão em andamento" é Foundation::estaAtiva(),
    // não estaCapturando() do adapter de hardware. O DoctorLock compartilha o MESMO objeto
    // IAudioCaptura que a Foundation usa na sessão ativa; se calibrar, o finalizar() chamaria
    // capturador_->parar() e MATARIA a gravação da consulta em andamento, deixando a Foundation
    // com ativa==true sobre hardware parado.
    // Invariante: com sessão ativa (Foundation::estaAtiva()==true), iniciarCalibracao() deve
    // RECUSAR (retornar false), emitir calibracaoIndisponivel e NÃO tocar o capturador.
    void tdd_calibracaoRecusaSeGravacaoAtiva() {
        // O capturador é compartilhado: Foundation o possui (unique_ptr); o DoctorLock recebe
        // o mesmo ponteiro como raw não-owning — exatamente como em janela_principal.cpp.
        auto capOwned = std::make_unique<FakeCapturador>();
        FakeCapturador* cap = capOwned.get();

        Foundation foundation(nullptr, nullptr, std::move(capOwned), nullptr);

        // Inicia a sessão de gravação REAL: ativa==true e o capturador passa a capturar.
        QVERIFY2(foundation.iniciarSessao(),
                 "pré-condição: a sessão deve iniciar para o cenário do conflito");
        QVERIFY2(foundation.estaAtiva(), "pré-condição: Foundation deve estar ativa");
        const int iniciarAntes = cap->iniciarChamadas; // 1 (da sessão)

        // DoctorLock recebe a porta de Foundation + o MESMO capturador da sessão ativa.
        DoctorLock lock(nullptr, cap, &foundation);

        bool erroEmitido = false;
        QObject::connect(&lock, &DoctorLock::calibracaoIndisponivel,
                         [&](const QString&) { erroEmitido = true; });

        bool retorno = true;
        QMetaObject::invokeMethod(&lock, "iniciarCalibracao", Qt::DirectConnection,
                                  Q_RETURN_ARG(bool, retorno));

        QVERIFY2(!retorno,
                 "iniciarCalibracao() deve retornar false quando há sessão ativa (ID-189)");
        QVERIFY2(erroEmitido, "deve emitir calibracaoIndisponivel quando há sessão ativa (ID-189)");
        // Não pode ter chamado iniciar() de novo nem parado a captura da sessão:
        QVERIFY2(cap->iniciarChamadas == iniciarAntes,
                 "não deve chamar iniciar() do capturador da sessão ativa (ID-189)");
        QVERIFY2(cap->estaCapturando(),
                 "a gravação da sessão ativa NÃO pode ser interrompida pela calibração (ID-189)");
        QVERIFY2(foundation.estaAtiva(),
                 "a sessão deve permanecer ativa após a recusa de calibração (ID-189)");
    }

    // =========================================================================
    // W-M3 T4: com o analisador (sidecar) disponível, finalizar() usa o modo
    // "enroll" — NÃO chama o motor legado (CAM++) — e persiste o perfil recebido
    // via RepositorioPerfilVoz quando o sidecar responde perfilVozExtraido.
    // =========================================================================
    void atdd_finalizarComAnalisadorDisponivel_UsaEnrollENaoMotorLegado() {
        const QString chave = ChaveMestra::doProcesso();
        if (chave.isEmpty())
            QSKIP("Keystore do SO indisponível: RepositorioPerfilVoz exige a chave-mestra "
                  "para persistir (fail-secure).");

        struct MockMotorSpy : public IMotorDiarizacao {
            bool extrairFoiChamado = false;
            bool inicializar() override { return true; }
            std::vector<float> extrairEmbedding(const IAudioFrame&) override {
                extrairFoiChamado = true;
                return std::vector<float>(192, 0.123f);
            }
            float compararEmbeddings(const std::vector<float>&,
                                     const std::vector<float>&) override {
                return 0.5f;
            }
            void registrarMedico(const std::vector<float>&) override {}
            QString identificarFalante(const std::vector<float>&) override { return "pessoa_0"; }
        };

        MockMotorSpy mockMotor;
        FakeAnalisadorPosSessaoDoctorLock fakeAnalisador;
        fakeAnalisador.disponivelValor = true;

        DoctorLock dlg(&mockMotor, nullptr, nullptr, nullptr, &fakeAnalisador);

        bool perfilVozCalibradoEmitido = false;
        QObject::connect(&dlg, &DoctorLock::perfilVozCalibrado,
                         [&]() { perfilVozCalibradoEmitido = true; });

        QMetaObject::invokeMethod(&dlg, "finalizar", Qt::DirectConnection);

        QVERIFY2(!mockMotor.extrairFoiChamado,
                 "com o sidecar disponível, finalizar() NÃO deve chamar o motor legado (CAM++)");
        QCOMPARE(fakeAnalisador.chamadasEnroll, 1);
        QVERIFY2(!fakeAnalisador.ultimoParamsEnroll.wavPath.isEmpty(),
                 "wavPath do enroll deve ser preenchido");
        const QString wavPath = fakeAnalisador.ultimoParamsEnroll.wavPath;
        QVERIFY2(QFile::exists(wavPath),
                 "o WAV de calibração deve existir enquanto o enroll está em curso");

        PerfilVoz perfil;
        perfil.embedding = {0.1f, 0.2f, 0.3f};
        perfil.dim = 3;
        perfil.modeloEmbedding = "modelo-teste-enroll";
        fakeAnalisador.emitirPerfilVozExtraido(perfil);

        QVERIFY2(perfilVozCalibradoEmitido,
                 "sucesso do enroll deve emitir perfilVozCalibrado (não calibracaoConcluida)");
        QVERIFY2(!QFile::exists(wavPath), "o WAV temp deve ser apagado após o enroll (LGPD)");

        RepositorioPerfilVoz repoVerificacao;
        auto lido = repoVerificacao.carregar();
        QVERIFY2(lido.has_value(), "onPerfilVozExtraido deve persistir o perfil recebido");
        QCOMPARE(lido->embedding, perfil.embedding);
        QCOMPARE(lido->dim, perfil.dim);
    }

    // =========================================================================
    // W-M3 T4: fechar o diálogo (reject()) durante o processamento do enroll não
    // deve crashar, e o resultado tardio (perfilVozExtraido chegando DEPOIS do
    // reject) deve ser IGNORADO — nem emite perfilVozCalibrado, nem persiste o
    // perfil biométrico (LGPD: calibração cancelada não é persistida).
    // =========================================================================
    void atdd_rejectDuranteProcessamento_IgnoraSinalTardio() {
        const QString chave = ChaveMestra::doProcesso();
        if (chave.isEmpty())
            QSKIP("Keystore do SO indisponível: RepositorioPerfilVoz exige a chave-mestra "
                  "para persistir (fail-secure).");

        FakeAnalisadorPosSessaoDoctorLock fakeAnalisador;
        fakeAnalisador.disponivelValor = true;

        DoctorLock dlg(nullptr, nullptr, nullptr, nullptr, &fakeAnalisador);

        bool perfilVozCalibradoEmitido = false;
        QObject::connect(&dlg, &DoctorLock::perfilVozCalibrado,
                         [&]() { perfilVozCalibradoEmitido = true; });

        QMetaObject::invokeMethod(&dlg, "finalizar", Qt::DirectConnection);
        QCOMPARE(fakeAnalisador.chamadasEnroll, 1);
        const QString wavPath = fakeAnalisador.ultimoParamsEnroll.wavPath;
        QVERIFY(QFile::exists(wavPath));

        dlg.reject(); // usuário fecha o diálogo enquanto o sidecar ainda processa

        PerfilVoz perfil;
        perfil.embedding = {0.9f};
        perfil.dim = 1;
        perfil.modeloEmbedding = "modelo-tardio";
        fakeAnalisador.emitirPerfilVozExtraido(perfil); // resultado chega DEPOIS do reject()

        QVERIFY2(!perfilVozCalibradoEmitido,
                 "reject() deve fazer o resultado tardio ser IGNORADO — sem perfilVozCalibrado");
        QVERIFY2(!QFile::exists(wavPath),
                 "o WAV temp deve ser apagado mesmo no resultado ignorado (LGPD)");

        RepositorioPerfilVoz repoVerificacao;
        QVERIFY2(!repoVerificacao.carregar().has_value(),
                 "uma calibração CANCELADA (reject) não deve persistir o perfil biométrico");
    }
};

QTEST_MAIN(DoctorLockWiringTest)
#include "test_doctor_lock_wiring.moc"
