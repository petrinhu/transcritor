#include "app/controlador_export.hpp"

#include "utils/iformatador.hpp"
#include "utils/logger.hpp"

#include <QFile>
#include <QFileInfo>
#include <QTextStream>

ControladorExport::ControladorExport(
    const std::map<int, std::unique_ptr<IFormatador>>* formatadores)
    : formatadores_(formatadores) {}

std::expected<QString, ErroExport>
ControladorExport::exportar(const QVector<SegmentoTranscricao>& segmentos,
                            const QMap<QString, QString>& aliases, int idFormato,
                            const QString& textoFallback, const QString& pathDestino) {

    if (pathDestino.isEmpty())
        return std::unexpected(ErroExport::PathVazio);

    // Nada a gravar: sem segmentos formatáveis E sem texto livre do editor.
    if (segmentos.isEmpty() && textoFallback.isEmpty())
        return std::unexpected(ErroExport::SemConteudo);

    // Seleção de conteúdo (idêntica à lógica original de exportarTranscricao):
    // formata pelo IFormatador do índice quando há segmentos e o formatador existe;
    // caso contrário grava o texto livre do editor (fallback).
    const bool temFormatador = formatadores_ && formatadores_->count(idFormato) > 0;

    QString conteudo;
    if (temFormatador && !segmentos.isEmpty()) {
        conteudo = formatadores_->at(idFormato)->formatar(segmentos, aliases);
    } else {
        conteudo = textoFallback;
    }

    // ID-369 (decisão do líder 2026-06-18): export NÃO mascara PII. Destino = LLM
    // externa que precisa do contexto (nome/datas) p/ o prontuário; disco LUKS +
    // sessão travada = risco-mínimo aceito. Os LOGS seguem anonimizados
    // (Logger/ID-151) -- concern separado, NÃO mexer.

    QFile file(pathDestino);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return std::unexpected(ErroExport::FalhaEscrita);

    QTextStream out(&file);
    out << conteudo;
    file.close();

    // Audit log: sem PII, apenas metadados da operação (ID-151 -- Logger anonimiza).
    LOG_INFO(QString("LGPD_AUDIT export: idFormato=%1 segmentos=%2 arquivo=%3")
                 .arg(idFormato)
                 .arg(segmentos.size())
                 .arg(QFileInfo(pathDestino).fileName()));

    return pathDestino;
}
