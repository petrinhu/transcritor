#include "utils/formatador_pdf.hpp"
#include <QDateTime>
#include <QTextStream>

QString FormatadorPDF::formatar(const QVector<SegmentoTranscricao>& segs,
                                const QMap<QString, QString>& aliases,
                                const QString& titulo) const {
    QString html;
    QTextStream ts(&html);

    ts << "<html><head><style>"
       << "body { font-family: 'Segoe UI', Roboto, sans-serif; line-height: 1.6; color: #232629; }"
       << "h1 { color: #3daee9; border-bottom: 2px solid #3daee9; padding-bottom: 10px; }"
       << ".meta { color: #7f8c8d; font-size: 0.9em; margin-bottom: 20px; }"
       << ".entry { margin-bottom: 15px; }"
       << ".time { color: #2980b9; font-weight: bold; font-family: monospace; }"
       << ".speaker { font-weight: bold; text-transform: uppercase; color: #2c3e50; }"
       << "</style></head><body>";

    // ID-241: toHtmlEscaped() previne injeção de markup no título (ex: "Consulta <Urgente>").
    ts << "<h1>" << (titulo.isEmpty() ? "Transcrição Médica" : titulo.toHtmlEscaped()) << "</h1>";
    ts << "<div class='meta'>Gerado em: "
       << QDateTime::currentDateTime().toString("dd/MM/yyyy hh:mm") << "</div>";

    for (const auto& seg : segs) {
        int64_t ms = seg.ts_ms;
        QString time = QString("[%1:%2:%3]")
                           .arg(ms / 3600000, 2, 10, QChar('0'))
                           .arg((ms / 60000) % 60, 2, 10, QChar('0'))
                           .arg((ms / 1000) % 60, 2, 10, QChar('0'));

        QString nome = aliases.value(seg.falante_id, seg.falante_id);

        ts << "<div class='entry'>"
           << "<span class='time'>" << time << "</span> "
           << "<span class='speaker'>" << nome.toHtmlEscaped() << "</span>: "
           << "<span>" << seg.texto.toHtmlEscaped() << "</span>"
           << "</div>";
    }

    ts << "</body></html>";
    return html;
}
