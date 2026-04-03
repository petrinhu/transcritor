/**
 * @file test_motor_diarizacao.cpp
 * @brief Testes unitários do MotorDiarizacao
 *
 * Cobertura: compararEmbeddings (pura matemática), identificarFalante,
 *            registrarMedico, reset, inicialização sem modelo.
 *
 * Nota: extrairEmbedding() requer modelo ONNX (não testado aqui).
 *       Todos os testes de lógica pura funcionam sem modelo carregado.
 */

#include <QtTest>
#include "backend/motor_diarizacao.hpp"
#include <cmath>

class TestMotorDiarizacao : public QObject {
    Q_OBJECT

private slots:

    // ─── Inicialização ────────────────────────────────────────────────────────

    void testeInicializacaoSemModelo() {
        MotorDiarizacao motor;
        // Sem o arquivo ecapa-tdnn.onnx presente → deve retornar false
        QVERIFY(!motor.inicializar());
    }

    // ─── compararEmbeddings ──────────────────────────────────────────────────

    void testeCompararIdenticos() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};
        // Produto interno de um vetor unitário consigo mesmo = 1.0
        QCOMPARE(motor.compararEmbeddings(emb, emb), 1.0f);
    }

    void testeCompararOrtogonais() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {0.0f, 1.0f, 0.0f};
        // Produto interno = 0 → sem similaridade
        QCOMPARE(motor.compararEmbeddings(emb1, emb2), 0.0f);
    }

    void testeCompararOpostos() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {-1.0f, 0.0f, 0.0f};
        // Produto interno = -1 → clampado a -1.0
        QCOMPARE(motor.compararEmbeddings(emb1, emb2), -1.0f);
    }

    void testeCompararVazios() {
        MotorDiarizacao motor;
        QCOMPARE(motor.compararEmbeddings({}, {}), 0.0f);
    }

    void testeCompararTamanhosDiferentes() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f};
        std::vector<float> emb2 = {1.0f, 0.0f, 0.0f};
        // Tamanhos diferentes → 0.0
        QCOMPARE(motor.compararEmbeddings(emb1, emb2), 0.0f);
    }

    void testeCompararSimilaridadeParcial() {
        MotorDiarizacao motor;
        // Vetores diagonais normalizados: [1/√2, 1/√2] vs [1, 0]
        const float inv_sqrt2 = 1.0f / std::sqrt(2.0f);
        std::vector<float> emb1 = {inv_sqrt2, inv_sqrt2};
        std::vector<float> emb2 = {1.0f, 0.0f};
        float sim = motor.compararEmbeddings(emb1, emb2);
        // Similaridade = cos(45°) ≈ 0.707
        QVERIFY(std::fabs(sim - inv_sqrt2) < 0.001f);
    }

    void testeCompararResultadoClampado() {
        MotorDiarizacao motor;
        // Resultado deve estar sempre em [-1.0, 1.0]
        std::vector<float> emb1 = {0.9f, 0.1f, 0.0f};
        std::vector<float> emb2 = {0.9f, 0.1f, 0.0f};
        float sim = motor.compararEmbeddings(emb1, emb2);
        QVERIFY(sim >= -1.0f && sim <= 1.0f);
    }

    // ─── identificarFalante ───────────────────────────────────────────────────

    void testeIdentificarFalanteVazio() {
        MotorDiarizacao motor;
        // Embedding vazio → Desconhecido
        QCOMPARE(motor.identificarFalante({}), QString("Desconhecido"));
    }

    void testeIdentificarNovoPaciente() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};
        // Primeiro falante desconhecido → PACIENTE 1
        QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE 1"));
    }

    void testeIdentificarFalanteReconhecido() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};
        motor.identificarFalante(emb); // Registra como PACIENTE 1
        // Mesmo embedding → reconhece o mesmo falante
        QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE 1"));
    }

    void testeIdentificarDoisPacientes() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {0.0f, 1.0f, 0.0f}; // ortogonal → diferente

        QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE 1"));
        QCOMPARE(motor.identificarFalante(emb2), QString("PACIENTE 2"));
    }

    void testeIdentificarMedico() {
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        // Mesmo embedding do médico → similaridade 1.0 > THRESHOLD_MEDICO (0.85) → MÉDICO
        QCOMPARE(motor.identificarFalante(embMedico), QString("MÉDICO"));
    }

    void testeMedicoNaoConfundidoComPaciente() {
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        std::vector<float> embPaciente = {0.0f, 1.0f, 0.0f}; // ortogonal

        motor.registrarMedico(embMedico);

        // Paciente diferente → NÃO é MÉDICO
        QString falante = motor.identificarFalante(embPaciente);
        QVERIFY(falante != QString("MÉDICO"));
    }

    // ─── registrarMedico ─────────────────────────────────────────────────────

    void testeRegistrarMedicoSubstituiAnterior() {
        MotorDiarizacao motor;
        std::vector<float> medico1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> medico2 = {0.0f, 1.0f, 0.0f};

        motor.registrarMedico(medico1);
        motor.registrarMedico(medico2); // Substitui

        // Agora medico2 é o MÉDICO
        QCOMPARE(motor.identificarFalante(medico2), QString("MÉDICO"));
    }

    // ─── reset ───────────────────────────────────────────────────────────────

    void testeResetLimpaFalantes() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};

        motor.identificarFalante(emb); // Registra PACIENTE 1
        motor.reset();

        // Após reset, mesmo embedding é novamente PACIENTE 1 (não PACIENTE 2)
        QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE 1"));
    }

    void testeResetMultiplosResets() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {0.0f, 1.0f, 0.0f};

        motor.identificarFalante(emb1);
        motor.identificarFalante(emb2);
        motor.reset();
        motor.reset(); // Segundo reset não deve crashar

        QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE 1"));
    }

    void testeResetNaoAffetaMedico() {
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        motor.reset(); // Reset limpa pacientes mas...
        // Verificar comportamento: reset() limpa pimpl_->falantes mas não embeddingMedico
        // O médico deve ainda ser reconhecido após reset de pacientes
        QString falante = motor.identificarFalante(embMedico);
        QCOMPARE(falante, QString("MÉDICO"));
    }
};

QTEST_GUILESS_MAIN(TestMotorDiarizacao)
#include "test_motor_diarizacao.moc"
