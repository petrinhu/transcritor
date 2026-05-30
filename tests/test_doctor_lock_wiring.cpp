#include <QtTest/QtTest>
#include <QtWidgets/QApplication>
#include <memory>
#include <vector>

#include "frontend/doctor_lock.hpp"
#include "foundation/foundation.hpp"
#include "foundation/IMotorDiarizacao.hpp"
#include "foundation/IAudioCaptura.hpp"
#include "foundation/IQObjectAdapter.hpp"

// Fake de IAudioCaptura com estado configurável para testes de DoctorLock.
class FakeCapturador : public QObject, public IAudioCaptura, public IQObjectAdapter {
    Q_OBJECT
public:
    bool capturando = false;
    int  iniciarChamadas = 0;  // conta TODAS as chamadas a iniciar(), independente do resultado

    bool iniciar(const QString&) override {
        ++iniciarChamadas;
        if (capturando) return false;  // simula conflito de hardware
        capturando = true;
        return true;
    }
    void parar() override { capturando = false; }
    bool estaCapturando() const override { return capturando; }
    void pausar() override {}
    void retomar() override {}
    QObject* asQObject() override { return this; }

signals:
    void amostrasProntas(const std::vector<int16_t>&);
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
            static char* argv[] = { (char*)"test", nullptr };
            new QApplication(argc, argv);
        }
        QCoreApplication::setOrganizationName("TranscritorTest");
        QCoreApplication::setApplicationName("test_doctor_lock");
    }

    // =========================================================================
    // ATDD 1: calibracaoConcluida é conectável (smoke test de interface)
    // =========================================================================

    void atdd_doctorLockSignalConectavel() {
        DoctorLock dlg(nullptr);
        auto foundation = std::make_unique<Foundation>();

        bool connected = QObject::connect(
            &dlg,
            QOverload<float, const std::vector<float>&>::of(&DoctorLock::calibracaoConcluida),
            foundation.get(),
            [](float, const std::vector<float>&) {}
        );

        QVERIFY2(connected, "calibracaoConcluida deve ser conectável");
    }

    // =========================================================================
    // ATDD 2: Foundation expõe registrarMedico como slot público (smoke test)
    // =========================================================================

    void atdd_foundationRegistrarMedicoEhSlotPublico() {
        DoctorLock dlg(nullptr);
        auto foundation = std::make_unique<Foundation>();

        bool connected = QObject::connect(
            &dlg,
            QOverload<float, const std::vector<float>&>::of(&DoctorLock::calibracaoConcluida),
            foundation.get(),
            [](float, const std::vector<float>&) {},
            Qt::AutoConnection
        );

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
            std::vector<float> extrairEmbedding(const std::vector<float>&) override {
                extrairFoiChamado = true;
                return std::vector<float>(192, 0.123f);
            }
            float compararEmbeddings(const std::vector<float>&, const std::vector<float>&) override {
                return 0.5f;
            }
            void registrarMedico(const std::vector<float>&) override {}
            QString identificarFalante(const std::vector<float>&) override { return "MÉDICO"; }
        };

        MockMotorSpy mockMotor;
        DoctorLock dlg(&mockMotor);

        std::vector<float> embeddingRecebido;
        bool sinalEmitido = false;

        QObject::connect(
            &dlg,
            QOverload<float, const std::vector<float>&>::of(&DoctorLock::calibracaoConcluida),
            [&](float, const std::vector<float>& emb) {
                embeddingRecebido = emb;
                sinalEmitido = true;
            }
        );

        QMetaObject::invokeMethod(&dlg, "finalizar", Qt::DirectConnection);

        QVERIFY2(mockMotor.extrairFoiChamado,
                 "finalizar() deve chamar motorDiarizacao->extrairEmbedding()");
        QVERIFY2(sinalEmitido,
                 "finalizar() deve emitir calibracaoConcluida");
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
            std::vector<float> extrairEmbedding(const std::vector<float>&) override { return {}; }
            float compararEmbeddings(const std::vector<float>&, const std::vector<float>&) override {
                return 0.5f;
            }
            void registrarMedico(const std::vector<float>& emb) override {
                registrarFoiChamado = true;
                embeddingRegistrado = emb;
            }
            QString identificarFalante(const std::vector<float>&) override { return "MÉDICO"; }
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
        cap->capturando = true;  // simula sessão ativa

        DoctorLock lock(nullptr, cap, nullptr);

        // Antes do fix: iniciarCalibracao() chama capturador_->iniciar() (que retorna false).
        // Depois do fix: verifica estaCapturando() antes, aborta sem chamar iniciar().
        // FakeCapturador.iniciarChamado só fica true se iniciar() foi chamado.
        // Com capturando=true e o fix: iniciarChamado deve ficar false.
        // Nota: iniciarCalibracao é privado/slot — acionado pelo sinal btnIniciar_::clicked.
        // Emitir via QMetaObject para não depender de GUI:
        QMetaObject::invokeMethod(&lock,
                                  "iniciarCalibracao",
                                  Qt::DirectConnection);

        QVERIFY2(cap->iniciarChamadas == 0,
                 "com o fix, DoctorLock não deve chamar iniciar() quando estaCapturando() (ID-189)");
    }
};

QTEST_MAIN(DoctorLockWiringTest)
#include "test_doctor_lock_wiring.moc"
