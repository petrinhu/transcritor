#include "app/controlador_export.hpp"

#include "utils/iformatador.hpp"
#include "middleware/anonimizador_lgpd.hpp"
#include "utils/logger.hpp"

#include <QFile>
#include <QFileInfo>
#include <QTextStream>

ControladorExport::ControladorExport(
    const std::map<int, std::unique_ptr<IFormatador>>* formatadores)
    : formatadores_(formatadores) {}

std::expected<QString, ErroExport> ControladorExport::exportar(
    const QVector<SegmentoTranscricao>& segmentos,
    const QMap<QString,QString>&        aliases,
    int                                 idFormato,
    const QString&                      textoFallback,
    const QString&                      pathDestino) {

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

    // ID-145: mascarar PII estruturada (CPF, telefone, datas) antes de gravar em disco.
    // Vale para AMBOS os caminhos (formatado ou fallback). Não é desidentificação
    // legal — a janela exige confirmação explícita do usuário (ID-171).
    MascaradorPII anon;
    const QString conteudoExport = anon.anonimizar(conteudo);

    QFile file(pathDestino);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return std::unexpected(ErroExport::FalhaEscrita);

    QTextStream out(&file);
    out << conteudoExport;
    file.close();

    // ID-145: audit log LGPD — sem PII, apenas metadados da operação.
    LOG_INFO(QString("LGPD_AUDIT export: idFormato=%1 segmentos=%2 arquivo=%3")
                 .arg(idFormato)
                 .arg(segmentos.size())
                 .arg(QFileInfo(pathDestino).fileName()));

    return pathDestino;
}
