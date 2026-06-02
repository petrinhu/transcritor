#pragma once

#include "foundation/segmento_transcricao.hpp"
#include <QVector>
#include <QMap>
#include <QString>
#include <map>
#include <memory>
#include <expected>

class IFormatador;  // utils/iformatador.hpp — incluído no .cpp (não vaza no header)

/**
 * @enum ErroExport
 * @brief Causas-de-falha distinguíveis da exportação (W5 ID-185 Fase 2, ADR-0003).
 *
 * Substitui um `bool` opaco no contrato de exportar(): cada falha tem tratamento
 * e mensagem de UI distintos na janela.
 */
enum class ErroExport {
    PathVazio,    ///< pathDestino vazio — chamador não resolveu o destino.
    FalhaEscrita, ///< QFile::open falhou (diretório inexistente, permissão, disco).
    SemConteudo   ///< sem segmentos E sem textoFallback — nada a gravar.
};

/**
 * @class ControladorExport
 * @brief Lógica de exportação de transcrição (formatar → mascarar PII → gravar).
 *
 * Camada: App (orquestra utils/formatadores + middleware/PII + I/O de arquivo).
 *
 * Extraído de JanelaPrincipal::exportarTranscricao() (W5 ID-185 Fase 2), que
 * acoplava UI a formatação e persistência. Os diálogos LGPD (aviso de dado
 * clínico em claro, ID-171), o QFileDialog e o feedback (QMessageBox) PERMANECEM
 * na janela — são UI pura. Esta classe recebe o path de destino já resolvido e
 * os dados já extraídos da UI (segmentos, aliases, índice de formato, texto de
 * fallback do editor) e devolve std::expected<QString, ErroExport>.
 *
 * Conformidade LGPD (ID-145): aplica MascaradorPII sobre o conteúdo ANTES de
 * gravar — PII estruturada (CPF/RG/telefone/datas) é mascarada em qualquer caminho
 * (formatado por IFormatador ou textoFallback). Não substitui desidentificação
 * legal (ver MascaradorPII), por isso a janela ainda exige confirmação explícita.
 *
 * Ownership: recebe um ponteiro NÃO-owning para o mapa de formatadores. O dono
 * (JanelaPrincipal, após mover o mapa do AppBootstrap) deve sobreviver a este
 * controlador.
 */
class ControladorExport {
public:
    explicit ControladorExport(
        const std::map<int, std::unique_ptr<IFormatador>>* formatadores);

    /**
     * @brief Formata, mascara PII e grava a transcrição em @p pathDestino.
     *
     * @param segmentos    Segmentos exibidos (vazio → usa @p textoFallback).
     * @param aliases      Mapa falante_id → nome de exibição (resolvido no formatador).
     * @param idFormato    Índice do formatador (0=MD, 1=SRT, 2=TXT, 3=JSON, 4=PDF).
     *                     Se ausente no mapa ou se não há segmentos, grava o fallback.
     * @param textoFallback Texto livre do editor — usado quando não há segmentos
     *                      ou quando o formatador do índice não existe.
     * @param pathDestino  Caminho completo do arquivo a criar (resolvido pela UI).
     * @return Path do arquivo criado, ou ErroExport.
     */
    [[nodiscard]] std::expected<QString, ErroExport> exportar(
        const QVector<SegmentoTranscricao>& segmentos,
        const QMap<QString,QString>&        aliases,
        int                                 idFormato,
        const QString&                      textoFallback,
        const QString&                      pathDestino);

private:
    const std::map<int, std::unique_ptr<IFormatador>>* formatadores_;
};
