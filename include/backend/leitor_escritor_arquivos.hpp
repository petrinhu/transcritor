#ifndef LEITOR_ESCRITOR_ARQUIVOS_HPP
#define LEITOR_ESCRITOR_ARQUIVOS_HPP

#include <QString>
#include <vector>
#include <cstdint>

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

    // Audio
    [[nodiscard]] std::vector<float> carregarAudio(const QString& caminho) const;
    [[nodiscard]] bool salvarAudio(const QString& caminho, const std::vector<float>& dados, int taxaAmostragem) const;

    // Transcript
    [[nodiscard]] bool salvarMarkdown(const QString& caminho, const QString& conteudo) const;
    [[nodiscard]] bool salvarJson(const QString& caminho, const QString& conteudo) const;
    [[nodiscard]] QString carregarArquivo(const QString& caminho) const;
};

#endif // LEITOR_ESCRITOR_ARQUIVOS_HPP
