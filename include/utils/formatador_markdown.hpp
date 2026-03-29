#ifndef FORMATADOR_MARKDOWN_HPP
#define FORMATADOR_MARKDOWN_HPP

#include <QString>
#include <vector>
#include <memory>

/**
 * @brief Formatador de saída Markdown estruturado
 * 
 * Responsabilidade única: Formatar transcrição com timestamps e falantes
 * 
 * Formato de saída:
 * [HH:MM:SS.mmm] [falante] texto
 */
class FormatadorMarkdown {
public:
    FormatadorMarkdown();
    ~FormatadorMarkdown();

    /**
     * @brief Formata segmento de transcrição
     * @param timestampMs Timestamp em milissegundos
     * @param falante Nome do falante (médico, pessoa1, etc.)
     * @param texto Texto transcrito
     * @return Linha formatada em Markdown
     */
    QString formatarSegmento(
        int64_t timestampMs,
        const QString& falante,
        const QString& texto
    );

    /**
     * @brief Formata transcrição completa
     * @param segmentos Lista de (timestamp, falante, texto)
     * @return Documento Markdown completo
     */
    QString formatarDocumento(
        const std::vector<std::tuple<int64_t, QString, QString>>& segmentos
    );

    /**
     * @brief Gera JSON sidecar com metadados
     * @param segmentos Lista de segmentos
     * @param metadados Metadados da sessão
     * @return JSON string
     */
    QString gerarJSONSidecar(
        const std::vector<std::tuple<int64_t, QString, QString>>& segmentos,
        const QVariantMap& metadados
    );

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // FORMATADOR_MARKDOWN_HPP
