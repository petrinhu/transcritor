#pragma once

#include "foundation/ICriptografia.hpp"
#include <QString>
#include <cstdint>
#include <vector>

/**
 * @class LeitorEscritorArquivos
 * @brief Leitura e escrita de arquivos de áudio e transcrição
 *
 * Camada: Backend
 * Responsabilidade: I/O de WAV, MP3, Markdown e JSON
 */
class LeitorEscritorArquivos {
public:
    LeitorEscritorArquivos() = default;
    ~LeitorEscritorArquivos() = default;

    // Audio (plaintext — uso interno/debug apenas; nunca chamar para dados médicos)
    [[nodiscard]] std::vector<float> carregarAudio(const QString& caminho) const;
    // ID-149: gravar áudio em claro viola o mandato "áudio nunca em plaintext".
    [[deprecated("Dados médicos: use salvarAudioCriptografado (ID-06). Plaintext proibido.")]]
    [[nodiscard]] bool
    salvarAudio(const QString& caminho, const std::vector<float>& dados, int taxaAmostragem) const;

    // Audio criptografado (ID-06 — nunca plaintext em disco)
    [[nodiscard]] bool salvarAudioCriptografado(const QString& caminho,
                                                const std::vector<float>& dados, int taxaAmostragem,
                                                ICriptografia& cripto) const;
    [[nodiscard]] std::vector<float> carregarAudioCriptografado(const QString& caminho,
                                                                ICriptografia& cripto) const;

    // Transcript
    [[nodiscard]] bool salvarMarkdown(const QString& caminho, const QString& conteudo) const;
    [[nodiscard]] bool salvarJson(const QString& caminho, const QString& conteudo) const;
    [[nodiscard]] QString carregarArquivo(const QString& caminho) const;
};
