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
     * ecapa-tdnn retorna FALSE de propósito: o repo speechbrain não publica um
     * .onnx oficial (só checkpoints PyTorch); o .onnx é gerado por conversão
     * local, cujo hash não é determinístico entre máquinas — não há artefato
     * para pinar. A proteção de integridade dele é o PIN LOCAL gravado no
     * primeiro download (GerenciadorModelos::salvarHashLocal → .hashes), não um
     * hash pinado. Distinguir "tem pin oficial" de "usa pin local" é a razão
     * deste predicado (ID-33, complementa o fail-secure de ID-178).
     */
    static bool temHashPinado(const QString& nomeModelo);
};

