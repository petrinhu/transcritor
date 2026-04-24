#include "utils/formatador_json.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDateTime>

QString FormatadorJSON::formatar(const QVector<SegmentoTranscricao>& segs,
                                 const QMap<QString,QString>&        aliases,
                                 const QString&                      titulo) const {
    QJsonObject root;
    root["titulo"]        = titulo.isEmpty() ? "Transcrição Médica" : titulo;
    root["data"]          = QDateTime::currentDateTime().toString(Qt::ISODate);
    root["versao_motor"]  = "whisper.cpp v1.7.2";

    QJsonArray array;
    for (const auto& seg : segs) {
        QString nome = aliases.value(seg.falante_id, seg.falante_id);
        QJsonObject obj;
        obj["timestamp_ms"] = static_cast<qint64>(seg.ts_ms);
        obj["falante"]      = nome;
        obj["texto"]        = seg.texto;
        array.append(obj);
    }
    root["segmentos"] = array;

    QJsonDocument doc(root);
    return doc.toJson(QJsonDocument::Indented);
}
