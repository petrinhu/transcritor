#include "middleware/gerenciador_dicionario.hpp"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QDebug>

namespace {

// CONTRATO LGPD (ID-227): o dicionário é base de conhecimento GENÉRICA (termos
// médicos universais: siglas, substâncias, marcas). Não é cifrado em repouso
// (ID-39 trataria isso) porque, por contrato, não pode conter dado pessoal.
// Como a inserção é texto livre digitado pelo usuário, este guarda fail-fast
// rejeita termos que tenham padrão de identificador pessoal (CPF, RG, CNS,
// e-mail), evitando que o canal livre vire vetor de vazamento de PII.
bool pareceIdentificadorPessoal(const QString& termo) {
    // CPF: 11 dígitos com ou sem máscara (000.000.000-00).
    static const QRegularExpression kCpf(
        QStringLiteral(R"(\b\d{3}\.?\d{3}\.?\d{3}-?\d{2}\b)"));
    // CNS (Cartão Nacional de Saúde): 15 dígitos contíguos.
    static const QRegularExpression kCns(QStringLiteral(R"(\b\d{15}\b)"));
    // E-mail.
    static const QRegularExpression kEmail(
        QStringLiteral(R"(\b[\w.%+-]+@[\w.-]+\.[A-Za-z]{2,}\b)"));
    // RG: 7 a 9 dígitos com separadores opcionais, sufixo dígito/X.
    static const QRegularExpression kRg(
        QStringLiteral(R"(\b\d{1,2}\.?\d{3}\.?\d{3}-?[\dxX]\b)"));

    const QString t = termo.trimmed();
    return kCpf.match(t).hasMatch()
        || kCns.match(t).hasMatch()
        || kEmail.match(t).hasMatch()
        || kRg.match(t).hasMatch();
}

} // namespace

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
        // ID-214: log sem o caminho (não é PII, mas mantém o canal de log livre de
        // valores variáveis — consistente com a política dos demais logs do módulo).
        qDebug() << "GerenciadorDicionario: recurso local preparado";
    }
}

QString GerenciadorDicionario::getCaminhoSiglas() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/siglas.json";
}

QString GerenciadorDicionario::getCaminhoMedicamentos() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/medicamentos.json";
}

bool GerenciadorDicionario::adicionarSigla(const QString& sigla, const QString& significado) {
    // CONTRATO LGPD: só aceitar termos genéricos (sigla técnica e seu significado).
    // Nunca armazenar nome de paciente, diagnóstico específico ou dado de saúde
    // individual. Guarda fail-fast contra identificadores pessoais (CPF/RG/CNS/email).
    if (pareceIdentificadorPessoal(sigla) || pareceIdentificadorPessoal(significado)) {
        qWarning() << "GerenciadorDicionario: sigla rejeitada (padrao de dado pessoal)";
        return false;
    }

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

    // ID-214: NÃO logar o valor (sigla/significado). Embora o dicionário seja base de
    // termos genéricos, é canal de texto livre digitado pelo usuário — logar o conteúdo
    // poderia vazar PII pro journald. Loga só a confirmação da operação.
    qDebug() << "GerenciadorDicionario: sigla adicionada";
    return true;
}

bool GerenciadorDicionario::adicionarMedicamento(const QString& nome) {
    // CONTRATO LGPD: só aceitar termos genéricos (classe, sigla, nome de substância
    // ou marca). Nunca armazenar nome de paciente, diagnóstico específico ou dado de
    // saúde individual. Guarda fail-fast contra identificadores pessoais (CPF/RG/CNS/email).
    if (pareceIdentificadorPessoal(nome)) {
        qWarning() << "GerenciadorDicionario: medicamento rejeitado (padrao de dado pessoal)";
        return false;
    }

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

    // ID-214: NÃO logar o nome do medicamento — canal de texto livre do usuário pode
    // virar vetor de vazamento de PII no journald. Loga só a confirmação da operação.
    qDebug() << "GerenciadorDicionario: medicamento adicionado";
    return true;
}
