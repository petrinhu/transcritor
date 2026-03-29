#ifndef MODEL_CHECKSUM_HPP
#define MODEL_CHECKSUM_HPP

#include <QString>

/**
 * @class ModelChecksum
 * @brief Validação de integridade de modelos Whisper usando SHA-256
 */
class ModelChecksum {
public:
    /**
     * @brief Calcula SHA-256 de um arquivo
     * @param caminhoArquivo Caminho para o arquivo
     * @return Hash SHA-256 em hexadecimal ou vazio se erro
     */
    static QString calcularSHA256(const QString& caminhoArquivo);

    /**
     * @brief Valida se o arquivo corresponde ao hash esperado
     * @param caminhoArquivo Caminho para o arquivo
     * @param hashEsperado Hash SHA-256 esperado (hex)
     * @return true se válido
     */
    static bool validar(const QString& caminhoArquivo, const QString& hashEsperado);

    /**
     * @brief Retorna o hash esperado para um modelo conhecido
     * @param nomeModelo Nome do modelo (tiny, base, etc.)
     * @return Hash SHA-256 esperado
     */
    static QString getHashEsperado(const QString& nomeModelo);
};

#endif // MODEL_CHECKSUM_HPP
