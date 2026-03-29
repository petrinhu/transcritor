#include "backend/leitor_escritor_arquivos.hpp"
#include <QFile>
#include <QTextStream>
#include <QDebug>
#include <fstream>

std::vector<float> LeitorEscritorArquivos::carregarAudio(const QString& caminho) const {
    qDebug() << "LeitorEscritorArquivos: Carregando" << caminho;
    // TODO: Implementar com libavcodec
    return {};
}

bool LeitorEscritorArquivos::salvarAudio(const QString& caminho, const std::vector<float>& dados, int taxaAmostragem) const {
    qDebug() << "LeitorEscritorArquivos: Salvando" << caminho;
    // TODO: Implementar WAV header + dados
    return false;
}

bool LeitorEscritorArquivos::salvarMarkdown(const QString& caminho, const QString& conteudo) const {
    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "LeitorEscritorArquivos: Falha ao abrir" << caminho;
        return false;
    }
    QTextStream out(&arquivo);
    out << conteudo;
    return true;
}

bool LeitorEscritorArquivos::salvarJson(const QString& caminho, const QString& conteudo) const {
    return salvarMarkdown(caminho, conteudo);
}

QString LeitorEscritorArquivos::carregarArquivo(const QString& caminho) const {
    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "LeitorEscritorArquivos: Falha ao abrir" << caminho;
        return {};
    }
    return QTextStream(&arquivo).readAll();
}
