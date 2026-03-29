#ifndef MOTOR_DIARIZACAO_HPP
#define MOTOR_DIARIZACAO_HPP

#include <QString>
#include <vector>
#include <memory>

/**
 * @brief Motor de diarização de falantes
 * 
 * Responsabilidade única: Identificar e separar falantes diferentes
 * 
 * Usa clustering de embeddings para distinguir médico vs pacientes.
 */
class MotorDiarizacao {
public:
    MotorDiarizacao();
    ~MotorDiarizacao();

    /**
     * @brief Inicializa motor de diarização
     * @return true se sucesso
     */
    bool inicializar();

    /**
     * @brief Extrai embedding de segmento de áudio
     * @param amostras Áudio em float32
     * @return Embedding vector ou vazio se erro
     */
    std::vector<float> extrairEmbedding(const std::vector<float>& amostras);

    /**
     * @brief Compara dois embeddings
     * @param emb1 Primeiro embedding
     * @param emb2 Segundo embedding
     * @return Similaridade (0.0 a 1.0, 1.0 = idêntico)
     */
    float compararEmbeddings(
        const std::vector<float>& emb1,
        const std::vector<float>& emb2
    );

    /**
     * @brief Registra embedding do médico (falante principal)
     * @param embedding Embedding do médico
     */
    void registrarMedico(const std::vector<float>& embedding);

    /**
     * @brief Identifica falante a partir de embedding
     * @param embedding Embedding a identificar
     * @return "médico", "pessoa1", "pessoa2", etc.
     */
    QString identificarFalante(const std::vector<float>& embedding);

    /**
     * @brief Reseta todos os falantes conhecidos
     */
    void reset();

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // MOTOR_DIARIZACAO_HPP
