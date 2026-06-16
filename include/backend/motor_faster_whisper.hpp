#pragma once

#include "foundation/IMotorTranscricao.hpp"
#include <memory>
#include <optional>
#include <string>
#include <vector>

/**
 * @brief Adapter: IMotorTranscricao via CTranslate2 (faster-whisper).
 *
 * Camada: Backend
 * Responsabilidade única: inferência STT com CTranslate2 + mel spectrogram (pocketfft).
 * Depende de: IMotorTranscricao (Foundation port).
 *
 * Compilação: requer -DWITH_FASTER_WHISPER=ON no CMake.
 * Sem a flag, transcrever() retorna nullopt; restante funciona normalmente.
 */
class MotorFasterWhisper : public IMotorTranscricao {
public:
    MotorFasterWhisper();
    ~MotorFasterWhisper() override;

    // IMotorTranscricao
    bool carregarModelo(const QString& caminho) override;
    bool modeloCarregado() const override;
    std::optional<ResultadoTranscricao> transcrever(IAudioFrame&& frame,
                                                    const QString& idioma = "pt") override;
    void definirPromptInicial(const QString& prompt) override;
    QString backendAtivo() const override;

    /**
     * @brief Decodifica uma sequência de tokens BPE crus do Whisper em texto legível.
     *
     * O tokenizer do Whisper (estilo GPT-2) usa byte-level BPE: cada token é uma
     * string onde os bytes UTF-8 do texto foram mapeados para code points unicode
     * "imprimíveis" via a tabela `bytes_to_unicode` (Radford et al.). Concatenar os
     * tokens crus produz lixo (ex.: `ĠPacienteĠdoĠsexo`, `ção`→`Ã§Ã£o`).
     *
     * Este método: (1) concatena os tokens ignorando os especiais (`<|...|>`),
     * (2) reverte cada code point unicode para o byte original via o mapa inverso,
     * (3) interpreta a sequência de bytes resultante como UTF-8 → texto correto.
     *
     * Função PURA e estática — testável sem modelo CTranslate2 carregado.
     *
     * @param tokens Tokens BPE crus (ex.: `result.sequences[0]`).
     * @return Texto decodificado em UTF-8 (acentos e espaços corretos).
     */
    static QString decodificarBpeBytes(const std::vector<std::string>& tokens);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
