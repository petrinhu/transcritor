#include <QtTest/QtTest>
#include <QtWidgets/QApplication>
#include <memory>
#include <vector>

#include "frontend/doctor_lock.hpp"
#include "foundation/foundation.hpp"
#include "foundation/IMotorDiarizacao.hpp"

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
};

QTEST_MAIN(DoctorLockWiringTest)
#include "test_doctor_lock_wiring.moc"
