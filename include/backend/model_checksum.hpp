#pragma once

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

    /**
     * @brief Indica se o modelo tem um hash SHA-256 OFICIAL pinado em código.
     * @param nomeModelo Nome do modelo (tiny, base, small, medium, large-v3, ...)
     * @return true se getHashEsperado() é não-vazio (artefato oficial pinado).
     *
     * Os modelos Whisper multilinguagem (tiny..large-v3) têm hash pinado e
     * retornam true — a integridade é garantida por validar() fail-secure.
     *
     * O modelo de diarização "diarizacao" (CAM++ advanced, ID-288/F5) também
     * retorna true: é artefato oficial estável (release sherpa-onnx) com SHA-256
     * pinado. Substituiu o antigo "ecapa-tdnn" (conversão local sem hash estável,
     * que retornava false e dependia apenas do pin local). Distinguir "tem pin
     * oficial" de "usa pin local" segue sendo a razão deste predicado (ID-33,
     * complementa o fail-secure de ID-178).
     */
    static bool temHashPinado(const QString& nomeModelo);
};
