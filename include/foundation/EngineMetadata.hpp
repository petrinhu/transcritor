#pragma once

#include <QString>
#include <QStringList>

/**
 * @brief Metadados de um engine STT (Speech-to-Text).
 *
 * Descreve capacidades, requisitos e identificação de um motor de transcrição.
 */
struct EngineMetadata {
    QString     key;              ///< Identificador único do engine ("whisper", "pyannote", etc)
    QString     nomeDisplay;      ///< Nome amigável para UI
    QStringList idiomas;          ///< Idiomas suportados (vazio = suporta todos)
    int         vramMinMB = 0;    ///< VRAM mínima em MB (0 = CPU-only, sem requisito de GPU)
    QString     descricao;        ///< Descrição breve para tooltip/help

    /**
     * @brief Comparação de igualdade — defaulted em C++20.
     */
    bool operator==(const EngineMetadata&) const = default;
};
