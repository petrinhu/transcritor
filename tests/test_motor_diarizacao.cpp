/**
 * @file test_motor_diarizacao.cpp
 * @brief Testes unitários do MotorDiarizacao
 *
 * Cobertura: compararEmbeddings (pura matemática), identificarFalante,
 *            registrarMedico, reset, inicialização sem modelo,
 *            nome do médico configurável via QSettings (ID 17).
 *
 * Nota: extrairEmbedding() requer modelo ONNX (não testado aqui).
 *       Todos os testes de lógica pura funcionam sem modelo carregado.
 */

#include <QtTest>
#include <QSettings>
#include "backend/motor_diarizacao.hpp"
#include <cmath>

class TestMotorDiarizacao : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
    }

    void init() {
        QSettings s;
        s.remove("doctor/nome_medico");
        s.sync();
    }

    // ─── ID-174: identificarFalante retorna ID opaco "MEDICO" (sem PII no banco) ──
    //
    // O ID-17 original fazia identificarFalante() devolver o nome configurado do
    // médico. Isso vazava o nome real (PII) para a coluna `falante` TEXT do SQLite
    // em claro. Com o ID-174, o método retorna sempre o ID sintético opaco "MEDICO"
    // (sem acento, estável); o alias_map (ID-16, cifrado) traduz "MEDICO" → nome real
    // só na exibição. Os testes abaixo asseguram que NENHUM nome real escapa, mesmo
    // com "doctor/nome_medico" configurado.

    /**
     * @brief ID-174 — Mesmo com nome configurado no QSettings, identificarFalante()
     * retorna o ID opaco "MEDICO" (nunca o nome real).
     */
    void atdd_nomeMedicoConfiguravelViaQSettings() {
        QSettings s;
        s.setValue("doctor/nome_medico", "Dr. Oliveira");
        s.sync();

        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        QString resultado = motor.identificarFalante(embMedico);
        QCOMPARE(resultado, QString("MEDICO"));
        // Garante que o nome real NÃO vazou
        QVERIFY(resultado != QString("Dr. Oliveira"));
    }

    /**
     * @brief ID-174 — Sem configuração no QSettings, o médico ainda é "MEDICO" opaco.
     */
    void atdd_nomeMedicoPadraoEhMedico() {
        // init() já limpou "doctor/nome_medico"
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        QCOMPARE(motor.identificarFalante(embMedico), QString("MEDICO"));
    }

    /**
     * @brief ID-174 — Trocar o nome em QSettings não muda o ID opaco retornado:
     * é sempre "MEDICO", antes e depois da configuração.
     */
    void tdd_nomeMedicoRefletidoDinamicamente() {
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        // Primeira chamada sem nome → ID opaco "MEDICO"
        QCOMPARE(motor.identificarFalante(embMedico), QString("MEDICO"));

        // Configura nome real
        QSettings s;
        s.setValue("doctor/nome_medico", "Dra. Ana");
        s.sync();

        // Segunda chamada → continua "MEDICO" (o nome real NÃO escapa para o banco)
        QString resultado = motor.identificarFalante(embMedico);
        QCOMPARE(resultado, QString("MEDICO"));
        QVERIFY(resultado != QString("Dra. Ana"));
    }

    /**
     * @brief TDD ID-30 — Limite de 9 falantes além do médico.
     *
     * Ao atingir 9 falantes desconhecidos, o 10º deve retornar "Desconhecido"
     * em vez de criar "PACIENTE 10".
     */
    void tdd_limiteNoveFalantes() {
        MotorDiarizacao motor;

        // Cria 9 embeddings ortogonais (falantes distintos)
        for (int i = 0; i < 9; ++i) {
            std::vector<float> emb(9, 0.0f);
            emb[static_cast<size_t>(i)] = 1.0f;
            QString nome = motor.identificarFalante(emb);
            QCOMPARE(nome, QString("PACIENTE %1").arg(i + 1));
        }

        // 10º falante ortogonal → deve retornar "Desconhecido"
        std::vector<float> emb10(10, 0.0f);
        emb10[9] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb10), QString("Desconhecido"));
    }

    // ─── Inicialização ────────────────────────────────────────────────────────

    void tdd_InicializacaoSemModelo() {
        MotorDiarizacao motor;
        // Sem o arquivo ecapa-tdnn.onnx presente → deve retornar false
        QVERIFY(!motor.inicializar());
    }

    // ─── compararEmbeddings ──────────────────────────────────────────────────

    void tdd_CompararIdenticos() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};
        // Produto interno de um vetor unitário consigo mesmo = 1.0
        QCOMPARE(motor.compararEmbeddings(emb, emb), 1.0f);
    }

    void tdd_CompararOrtogonais() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {0.0f, 1.0f, 0.0f};
        // Produto interno = 0 → sem similaridade
        QCOMPARE(motor.compararEmbeddings(emb1, emb2), 0.0f);
    }

    void tdd_CompararOpostos() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {-1.0f, 0.0f, 0.0f};
        // Produto interno = -1 → clampado a -1.0
        QCOMPARE(motor.compararEmbeddings(emb1, emb2), -1.0f);
    }

    void tdd_CompararVazios() {
        MotorDiarizacao motor;
        QCOMPARE(motor.compararEmbeddings({}, {}), 0.0f);
    }

    void tdd_CompararTamanhosDiferentes() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f};
        std::vector<float> emb2 = {1.0f, 0.0f, 0.0f};
        // Tamanhos diferentes → 0.0
        QCOMPARE(motor.compararEmbeddings(emb1, emb2), 0.0f);
    }

    void tdd_CompararSimilaridadeParcial() {
        MotorDiarizacao motor;
        // Vetores diagonais normalizados: [1/√2, 1/√2] vs [1, 0]
        const float inv_sqrt2 = 1.0f / std::sqrt(2.0f);
        std::vector<float> emb1 = {inv_sqrt2, inv_sqrt2};
        std::vector<float> emb2 = {1.0f, 0.0f};
        float sim = motor.compararEmbeddings(emb1, emb2);
        // Similaridade = cos(45°) ≈ 0.707
        QVERIFY(std::fabs(sim - inv_sqrt2) < 0.001f);
    }

    void tdd_CompararResultadoClampado() {
        MotorDiarizacao motor;
        // Resultado deve estar sempre em [-1.0, 1.0]
        std::vector<float> emb1 = {0.9f, 0.1f, 0.0f};
        std::vector<float> emb2 = {0.9f, 0.1f, 0.0f};
        float sim = motor.compararEmbeddings(emb1, emb2);
        QVERIFY(sim >= -1.0f && sim <= 1.0f);
    }

    // ─── identificarFalante ───────────────────────────────────────────────────

    void tdd_IdentificarFalanteVazio() {
        MotorDiarizacao motor;
        // Embedding vazio → Desconhecido
        QCOMPARE(motor.identificarFalante({}), QString("Desconhecido"));
    }

    void tdd_IdentificarNovoPaciente() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};
        // Primeiro falante desconhecido → PACIENTE 1
        QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE 1"));
    }

    void tdd_IdentificarFalanteReconhecido() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};
        motor.identificarFalante(emb); // Registra como PACIENTE 1
        // Mesmo embedding → reconhece o mesmo falante
        QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE 1"));
    }

    void tdd_IdentificarDoisPacientes() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {0.0f, 1.0f, 0.0f}; // ortogonal → diferente

        QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE 1"));
        QCOMPARE(motor.identificarFalante(emb2), QString("PACIENTE 2"));
    }

    void tdd_IdentificarMedico() {
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        // Mesmo embedding do médico → similaridade 1.0 > THRESHOLD_MEDICO (0.85) →
        // ID opaco "MEDICO" (ID-174: nunca o nome real na coluna `falante`).
        QCOMPARE(motor.identificarFalante(embMedico), QString("MEDICO"));
    }

    void tdd_MedicoNaoConfundidoComPaciente() {
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        std::vector<float> embPaciente = {0.0f, 1.0f, 0.0f}; // ortogonal

        motor.registrarMedico(embMedico);

        // Paciente diferente → NÃO é o médico (ID-174: ID opaco "MEDICO")
        QString falante = motor.identificarFalante(embPaciente);
        QVERIFY(falante != QString("MEDICO"));
    }

    /**
     * @brief ID-174 — identificarFalante() devolve um ID sintético OPACO para o médico.
     *
     * Registra o médico com um nome real configurado e confirma que o retorno é
     * exatamente "MEDICO" (sem acento), nunca o nome real nem "MÉDICO" acentuado.
     * Garante que a coluna `falante` TEXT do SQLite não recebe PII em claro.
     */
    void tdd_identificarFalanteRetornaIdOpacoMedico() {
        QSettings s;
        s.setValue("doctor/nome_medico", "Dr. Teste Real");
        s.sync();

        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        QString resultado = motor.identificarFalante(embMedico);

        QCOMPARE(resultado, QString("MEDICO"));
        QVERIFY(resultado != QString("Dr. Teste Real")); // nome real não vaza
        QVERIFY(resultado != QString::fromUtf8("MÉDICO")); // nem o rótulo acentuado legado
    }

    // ─── registrarMedico ─────────────────────────────────────────────────────

    void tdd_RegistrarMedicoSubstituiAnterior() {
        MotorDiarizacao motor;
        std::vector<float> medico1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> medico2 = {0.0f, 1.0f, 0.0f};

        motor.registrarMedico(medico1);
        motor.registrarMedico(medico2); // Substitui

        // Agora medico2 é reconhecido como o médico → ID opaco "MEDICO" (ID-174)
        QCOMPARE(motor.identificarFalante(medico2), QString("MEDICO"));
    }

    // ─── reset ───────────────────────────────────────────────────────────────

    void tdd_ResetLimpaFalantes() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};

        motor.identificarFalante(emb); // Registra PACIENTE 1
        motor.reset();

        // Após reset, mesmo embedding é novamente PACIENTE 1 (não PACIENTE 2)
        QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE 1"));
    }

    void tdd_ResetMultiplosResets() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {0.0f, 1.0f, 0.0f};

        motor.identificarFalante(emb1);
        motor.identificarFalante(emb2);
        motor.reset();
        motor.reset(); // Segundo reset não deve crashar

        QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE 1"));
    }

    /**
     * @brief TDD ID-175 — reset() zera (OPENSSL_cleanse) e remove os embeddings
     * biométricos dos falantes da sessão.
     *
     * O estado interno (pimpl_->falantes) não é exposto, então validamos o efeito
     * pelo comportamento externo: após registrar DOIS pacientes distintos e chamar
     * reset(), a coleção de falantes deve estar vazia (size()==0) — comprovado porque
     * ambos os slots reiniciam (cada paciente, na ordem em que reaparece, recebe de
     * novo "PACIENTE 1" e "PACIENTE 2"). Se reset() não tivesse esvaziado a lista, o
     * próximo embedding distinto seria "PACIENTE 3". Exercita o caminho onde
     * zeroarVetorFloat roda sobre cada embedding antes de falantes.clear().
     *
     * Nota: não registra médico de propósito — assim o teste independe do formato do
     * ID do médico ("MEDICO"/"MÉDICO"), alterado por outro fix (ID-174) em paralelo.
     */
    void tdd_resetZeraFalantesEmbeddings() {
        MotorDiarizacao motor;
        std::vector<float> embA = {1.0f, 0.0f, 0.0f};
        std::vector<float> embB = {0.0f, 1.0f, 0.0f}; // ortogonal → falante distinto

        QCOMPARE(motor.identificarFalante(embA), QString("PACIENTE 1"));
        QCOMPARE(motor.identificarFalante(embB), QString("PACIENTE 2"));

        motor.reset(); // zera + remove os 2 embeddings → falantes.size() == 0

        // Coleção vazia: a contagem de slots reinicia do zero para AMBOS os pacientes.
        QCOMPARE(motor.identificarFalante(embA), QString("PACIENTE 1"));
        QCOMPARE(motor.identificarFalante(embB), QString("PACIENTE 2"));
    }

    void tdd_ResetNaoAffetaMedico() {
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        motor.reset(); // Reset limpa pacientes mas...
        // Verificar comportamento: reset() limpa pimpl_->falantes mas não embeddingMedico
        // O médico deve ainda ser reconhecido após reset de pacientes → ID opaco "MEDICO"
        QString falante = motor.identificarFalante(embMedico);
        QCOMPARE(falante, QString("MEDICO"));
    }
};

QTEST_GUILESS_MAIN(TestMotorDiarizacao)
#include "test_motor_diarizacao.moc"
