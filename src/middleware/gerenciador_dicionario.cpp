#include "middleware/gerenciador_dicionario.hpp"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDebug>

GerenciadorDicionario::GerenciadorDicionario(QObject* parent) : QObject(parent) {
    prepararArquivosLocais();
}

void GerenciadorDicionario::prepararArquivosLocais() {
    QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(appData);

    copiarRecursoSeNecessario(":/data/siglas.json", getCaminhoSiglas());
    copiarRecursoSeNecessario(":/data/medicamentos.json", getCaminhoMedicamentos());
}

void GerenciadorDicionario::copiarRecursoSeNecessario(const QString& recurso, const QString& destino) {
    if (!QFile::exists(destino)) {
        QFile::copy(recurso, destino);
        QFile::setPermissions(destino, QFile::ReadOwner | QFile::WriteOwner);
        qDebug() << "GerenciadorDicionario: Arquivo copiado para" << destino;
    }
}

QString GerenciadorDicionario::getCaminhoSiglas() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/siglas.json";
}

QString GerenciadorDicionario::getCaminhoMedicamentos() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/medicamentos.json";
}

bool GerenciadorDicionario::adicionarSigla(const QString& sigla, const QString& significado) {
    QFile file(getCaminhoSiglas());
    if (!file.open(QIODevice::ReadWrite)) return false;

    QByteArray data = file.readAll();
    QJsonDocument doc = QJsonDocument::fromJson(data);
    QJsonArray array = doc.array();

    // Verifica duplicata
    for (const auto& val : array) {
        if (val.toObject()["chave"].toString().toLower() == sigla.toLower()) {
            file.close();
            return false; 
        }
    }

    QJsonObject novaSigla;
    novaSigla["chave"] = sigla.toUpper();
    novaSigla["significado"] = significado;
    novaSigla["categoria"] = "Usuario";
    array.append(novaSigla);

    file.resize(0);
    file.write(QJsonDocument(array).toJson());
    file.close();
    
    qDebug() << "GerenciadorDicionario: Sigla adicionada:" << sigla;
    return true;
}

bool GerenciadorDicionario::adicionarMedicamento(const QString& nome) {
    QFile file(getCaminhoMedicamentos());
    if (!file.open(QIODevice::ReadWrite)) return false;

    QByteArray data = file.readAll();
    QJsonDocument doc = QJsonDocument::fromJson(data);
    QJsonObject root = doc.object();

    if (root.contains(nome.toLower())) {
        file.close();
        return false;
    }

    QJsonObject detalhes;
    detalhes["marcas"] = QJsonArray();
    detalhes["var_fonetica"] = QJsonArray({nome.toLower()});
    
    root[nome.toLower()] = detalhes;

    file.resize(0);
    file.write(QJsonDocument(root).toJson());
    file.close();

    qDebug() << "GerenciadorDicionario: Medicamento adicionado:" << nome;
    return true;
}
