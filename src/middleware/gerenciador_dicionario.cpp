#include "middleware/gerenciador_dicionario.hpp"
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {

// CONTRATO LGPD (ID-227): o dicionário é base de conhecimento GENÉRICA (termos
// médicos universais: siglas, substâncias, marcas). Não é cifrado em repouso
// (ID-39 trataria isso) porque, por contrato, não pode conter dado pessoal.
// Como a inserção é texto livre digitado pelo usuário, este guarda fail-fast
// rejeita termos que tenham padrão de identificador pessoal (CPF, RG, CNS,
// e-mail), evitando que o canal livre vire vetor de vazamento de PII.
bool pareceIdentificadorPessoal(const QString& termo) {
    // CPF: 11 dígitos com ou sem máscara (000.000.000-00).
    static const QRegularExpression kCpf(QStringLiteral(R"(\b\d{3}\.?\d{3}\.?\d{3}-?\d{2}\b)"));
    // CNS (Cartão Nacional de Saúde): 15 dígitos contíguos.
    static const QRegularExpression kCns(QStringLiteral(R"(\b\d{15}\b)"));
    // E-mail.
    static const QRegularExpression kEmail(
        QStringLiteral(R"(\b[\w.%+-]+@[\w.-]+\.[A-Za-z]{2,}\b)"));
    // RG: 7 a 9 dígitos com separadores opcionais, sufixo dígito/X.
    static const QRegularExpression kRg(QStringLiteral(R"(\b\d{1,2}\.?\d{3}\.?\d{3}-?[\dxX]\b)"));

    const QString t = termo.trimmed();
    return kCpf.match(t).hasMatch() || kCns.match(t).hasMatch() || kEmail.match(t).hasMatch() ||
           kRg.match(t).hasMatch();
}

} // namespace

GerenciadorDicionario::GerenciadorDicionario(QObject* parent) : QObject(parent) {
    prepararArquivosLocais();
}

void GerenciadorDicionario::prepararArquivosLocais() {
    QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(appData);

    copiarRecursoSeNecessario(":/data/siglas.json", getCaminhoSiglas(), TipoJson::Array);
    copiarRecursoSeNecessario(":/data/medicamentos.json", getCaminhoMedicamentos(),
                              TipoJson::Objeto);
}

bool GerenciadorDicionario::arquivoJsonValido(const QString& caminho, TipoJson tipo) {
    QFile file(caminho);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray data = file.readAll();
    file.close();

    QJsonParseError erro{};
    const QJsonDocument doc = QJsonDocument::fromJson(data, &erro);
    if (erro.error != QJsonParseError::NoError)
        return false;
    return tipo == TipoJson::Array ? doc.isArray() : doc.isObject();
}

void GerenciadorDicionario::copiarRecursoSeNecessario(const QString& recurso,
                                                      const QString& destino, TipoJson tipo) {
    // Auto-cura: só preserva o arquivo local se ele for JSON válido do tipo esperado.
    // Ausente OU corrompido → (re)copia o recurso embarcado, que é a fonte de verdade.
    if (arquivoJsonValido(destino, tipo))
        return;

    // Remoção explícita: QFile::copy NÃO sobrescreve um destino existente (ex.: o
    // arquivo legado corrompido). Sem o remove, a cópia falharia e o lixo persistiria.
    if (QFile::exists(destino))
        QFile::remove(destino);

    if (QFile::copy(recurso, destino)) {
        QFile::setPermissions(destino, QFile::ReadOwner | QFile::WriteOwner);
        // ID-214: log sem o caminho (não é PII, mas mantém o canal de log livre de
        // valores variáveis — consistente com a política dos demais logs do módulo).
        qDebug() << "GerenciadorDicionario: recurso local preparado";
    } else {
        qWarning() << "GerenciadorDicionario: falha ao preparar recurso local";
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
    if (!file.open(QIODevice::ReadWrite))
        return false;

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
    if (!file.open(QIODevice::ReadWrite))
        return false;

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

// ─────────────────────────────────────────────────────────────────────────────
// ID-39 — Leitura (porta): listagem de termos cadastrados
// ─────────────────────────────────────────────────────────────────────────────

QStringList GerenciadorDicionario::listarMedicamentos() const {
    // medicamentos.json = QJsonObject cujas CHAVES são os nomes (lower-case).
    // Listar = devolver as chaves do objeto raiz. Arquivo ausente → lista vazia
    // (não é erro: estado "dicionário sem medicamentos do usuário").
    QFile file(getCaminhoMedicamentos());
    if (!file.open(QIODevice::ReadOnly))
        return {};

    const QByteArray data = file.readAll();
    file.close();

    const QJsonObject root = QJsonDocument::fromJson(data).object();
    return root.keys();
}

QStringList GerenciadorDicionario::listarSiglas() const {
    // siglas.json = QJsonArray de objetos { "chave", "significado", "categoria" }.
    // Listar = devolver o campo "chave" de cada objeto. Arquivo ausente → vazia.
    QFile file(getCaminhoSiglas());
    if (!file.open(QIODevice::ReadOnly))
        return {};

    const QByteArray data = file.readAll();
    file.close();

    const QJsonArray array = QJsonDocument::fromJson(data).array();
    QStringList chaves;
    chaves.reserve(array.size());
    for (const auto& val : array) {
        const QString chave = val.toObject()["chave"].toString();
        if (!chave.isEmpty())
            chaves << chave;
    }
    return chaves;
}

// ─────────────────────────────────────────────────────────────────────────────
// ID-39 — Remoção (fora da porta, só no concreto)
// ─────────────────────────────────────────────────────────────────────────────

bool GerenciadorDicionario::removerMedicamento(const QString& nome) {
    // Chave normalizada em lower-case na inserção → remover pela mesma normalização.
    QFile file(getCaminhoMedicamentos());
    if (!file.open(QIODevice::ReadWrite))
        return false;

    const QByteArray data = file.readAll();
    QJsonObject root = QJsonDocument::fromJson(data).object();

    const QString chave = nome.toLower();
    if (!root.contains(chave)) {
        file.close();
        return false; // não existia: nada a remover
    }

    root.remove(chave);

    file.resize(0);
    file.write(QJsonDocument(root).toJson());
    file.close();

    // ID-214: não logar o nome — só a confirmação da operação.
    qDebug() << "GerenciadorDicionario: medicamento removido";
    return true;
}

bool GerenciadorDicionario::removerSigla(const QString& sigla) {
    // Dedup/armazenamento de sigla é case-insensitive (compara toLower, grava
    // toUpper). Remover compara toLower contra cada "chave" e reescreve o array
    // sem a entrada casada.
    QFile file(getCaminhoSiglas());
    if (!file.open(QIODevice::ReadWrite))
        return false;

    const QByteArray data = file.readAll();
    const QJsonArray array = QJsonDocument::fromJson(data).array();

    const QString alvo = sigla.toLower();
    QJsonArray restante;
    bool removeu = false;
    for (const auto& val : array) {
        const QJsonObject obj = val.toObject();
        if (obj["chave"].toString().toLower() == alvo) {
            removeu = true; // pula esta entrada
            continue;
        }
        restante.append(obj);
    }

    if (!removeu) {
        file.close();
        return false; // não existia
    }

    file.resize(0);
    file.write(QJsonDocument(restante).toJson());
    file.close();

    // ID-214: não logar o valor — só a confirmação da operação.
    qDebug() << "GerenciadorDicionario: sigla removida";
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// ID-39 — Importação em lote (fora da porta, só no concreto)
// ─────────────────────────────────────────────────────────────────────────────

int GerenciadorDicionario::importarMedicamentos(const QStringList& nomes) {
    // Reaproveita adicionarMedicamento (que já aplica o guarda anti-PII e a
    // deduplicação). Conta apenas os efetivamente adicionados — duplicatas e
    // termos rejeitados por PII NÃO entram na contagem.
    int adicionados = 0;
    for (const QString& nome : nomes) {
        if (adicionarMedicamento(nome))
            ++adicionados;
    }
    return adicionados;
}

int GerenciadorDicionario::importarSiglas(const QMap<QString, QString>& siglasSignificado) {
    // Reaproveita adicionarSigla (guarda anti-PII + dedup case-insensitive).
    // Conta só as efetivamente adicionadas.
    int adicionadas = 0;
    for (auto it = siglasSignificado.constBegin(); it != siglasSignificado.constEnd(); ++it) {
        if (adicionarSigla(it.key(), it.value()))
            ++adicionadas;
    }
    return adicionadas;
}
