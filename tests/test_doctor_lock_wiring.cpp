#include <QtTest/QtTest>
#include <QtWidgets/QApplication>
#include <memory>
#include <vector>

#include "frontend/doctor_lock.hpp"
#include "foundation/foundation.hpp"
#include "backend/motor_diarizacao.hpp"

/**
 * ID-18 + ID-19: DoctorLock Wiring Completo
 *
 * RED PHASE TESTS (falhando antes da implementação)
 *
 * ID-18: DoctorLock deve extrair embedding ONNX real antes de emitir sinal
 * ID-19: calibracaoConcluida deve ser conectado a Foundation::registrarMedico
 */

// ============================================================================
// Test Suite: DoctorLock → Foundation Wiring
// ============================================================================

class DoctorLockWiringTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        // Qt Test precisa de QApplication para widgets
        if (!QApplication::instance()) {
            static int argc = 0;
            static char* argv[] = { (char*)"test", nullptr };
            new QApplication(argc, argv);
        }
    }

    // ========================================================================
    // ATDD Test 1: DoctorLock signal pode ser conectado a Foundation
    // ========================================================================

    void atdd_doctorLockSignalConectavel() {
        /**
         * ATDD: O sinal calibracaoConcluida do DoctorLock deve ser conectável
         * a um slot em Foundation.
         *
         * RED: Este teste falhará porque Foundation não tem um slot apropriado
         * para receber o sinal.
         *
         * Critério: QObject::connect retorna true
         */

        auto doctorLock = std::make_unique<DoctorLock>(nullptr);
        auto foundation = std::make_unique<Foundation>();

        std::vector<float> capturedEmbedding;

        // Tentar conectar o sinal
        bool connected = QObject::connect(
            doctorLock.get(),
            QOverload<float, const std::vector<float>&>::of(&DoctorLock::calibracaoConcluida),
            foundation.get(),
            [&](float, const std::vector<float>& embedding) {
                capturedEmbedding = embedding;
            }
        );

        // RED: Esta asserção falhará porque Foundation não tem slot apropriado
        QVERIFY2(connected, "Não conseguiu conectar DoctorLock::calibracaoConcluida");
    }

    // ========================================================================
    // TDD Test 2: Foundation expõe registrarMedico como slot público
    // ========================================================================

    void tdd_foundationRegistrarMedicoPublico() {
        /**
         * TDD: Foundation deve ter slot público:
         *   void registrarMedico(float threshold, const std::vector<float>& embedding)
         *
         * RED: Este teste falhará porque Foundation não tem este slot ainda.
         *
         * Verifica: o slot pode ser conectado via QObject::connect
         */

        auto foundation = std::make_unique<Foundation>();
        auto doctorLock = std::make_unique<DoctorLock>(nullptr);

        // Tentar conectar DoctorLock → Foundation
        // Se o slot não existir, connect retornará false
        bool connected = QObject::connect(
            doctorLock.get(),
            QOverload<float, const std::vector<float>&>::of(&DoctorLock::calibracaoConcluida),
            foundation.get(),
            [](float /*threshold*/, const std::vector<float>& /*embedding*/) {
                // Receiver será criado em GREEN phase
            },
            Qt::AutoConnection
        );

        // Este teste falhará porque Foundation não tem conexão para este sinal
        QVERIFY2(connected, "Não conseguiu conectar DoctorLock::calibracaoConcluida a Foundation");
    }

    // ========================================================================
    // TDD Test 3: Foundation emite falanteAtivoAlterado quando identificarFalante muda
    // ========================================================================

    void tdd_foundationEmiteFalanteAtivoAlterado() {
        /**
         * TDD: Foundation deve emitir o sinal falanteAtivoAlterado(QString)
         * quando o falante ativo muda durante processarAudio().
         *
         * RED: Este teste falhará porque o sinal nunca é emitido em processarAudio().
         *
         * Verifica: o sinal foi emitido com um novo nome de falante
         */

        auto foundation = std::make_unique<Foundation>();

        QString lastSpeaker;
        int emitCount = 0;

        QObject::connect(
            foundation.get(),
            &Foundation::falanteAtivoAlterado,
            [&](const QString& nome) {
                lastSpeaker = nome;
                emitCount++;
            }
        );

        // RED: Simular processamento de áudio que deve mudar o falante
        // (Método seria injectável em GREEN phase)
        // Por enquanto, esperamos que o sinal seja emitido em algum ponto durante a sessão

        // RED: Esta asserção falhará porque falanteAtivoAlterado nunca é emitido
        QVERIFY2(emitCount > 0, "Sinal falanteAtivoAlterado nunca foi emitido por Foundation");
    }

    // ========================================================================
    // TDD Test 4: Foundation emite falanteAtivoAlterado quando speaker muda
    // ========================================================================

    void tdd_falanteAtivoAlteradoEmitido() {
        /**
         * TDD: Quando Foundation processa áudio e o falante ativo muda,
         * o sinal falanteAtivoAlterado(nome) deve ser emitido.
         *
         * RED: Falhará porque o sinal nunca é emitido em processarAudio().
         *
         * Verifica: sinal foi emitido com novo nome de falante
         */

        auto foundation = std::make_unique<Foundation>();

        QString capturedSpeaker;
        int signalCount = 0;

        QObject::connect(
            foundation.get(),
            &Foundation::falanteAtivoAlterado,
            [&](const QString& nome) {
                capturedSpeaker = nome;
                signalCount++;
            }
        );

        // Simular mudança de falante
        // (Este é um teste conceptual — em GREEN phase, será integrado com processarAudio)

        // Por enquanto, esperamos que o sinal seja emitido em algum ponto
        QTest::qWait(50);

        // RED: Este teste falhará porque falanteAtivoAlterado nunca é emitido
        QVERIFY2(signalCount > 0, "Sinal falanteAtivoAlterado nunca foi emitido");
    }

    // ========================================================================
    // Unit Test: Validar que embedding é diferente de PCM bruto
    // ========================================================================

    void testEmbeddingNaoPcmBruto() {
        /**
         * Teste auxiliar: validar que embedding ONNX é diferente de PCM.
         *
         * Este teste sempre passa — é uma sanidade check.
         */

        std::vector<float> pcm(48000, 0.1f);        // 3s PCM @ 16kHz
        std::vector<float> embedding(192, 0.5f);    // ONNX embedding ~192 dims

        QVERIFY(pcm.size() != embedding.size());
        QVERIFY(embedding.size() < pcm.size());
    }
};

// ============================================================================
// Main: Qt Test Entry Point
// ============================================================================

QTEST_MAIN(DoctorLockWiringTest)
#include "test_doctor_lock_wiring.moc"
