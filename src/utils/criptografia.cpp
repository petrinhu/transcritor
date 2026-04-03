#include "utils/criptografia.hpp"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <QFile>
#include <QDebug>

namespace {
    const int AES_KEY_SIZE = 32; // 256 bits
    const int IV_SIZE = 12;      // 96 bits recomendado para GCM
    const int TAG_SIZE = 16;     // 128 bits para tag de autenticação
}

Criptografia::Criptografia() {
    // Inicializa com uma chave padrão (deve ser alterada via setChaveMestre)
    setChaveMestre("vmt-default-secret-2026");
}

Criptografia::~Criptografia() = default;

void Criptografia::setChaveMestre(const QString& chave) {
    chave_ = gerarChaveDerivada(chave);
}

QByteArray Criptografia::gerarChaveDerivada(const QString& raw) {
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(raw.toUtf8().constData()), raw.toUtf8().size(), hash);
    return QByteArray(reinterpret_cast<const char*>(hash), AES_KEY_SIZE);
}

QByteArray Criptografia::criptografarTexto(const QString& texto) {
    QByteArray plaintext = texto.toUtf8();
    QByteArray iv(IV_SIZE, 0);
    RAND_bytes(reinterpret_cast<unsigned char*>(iv.data()), IV_SIZE);

    QByteArray ciphertext(plaintext.size(), 0);
    int len = 0;
    unsigned char tag[TAG_SIZE];

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr);
    EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, IV_SIZE, nullptr);
    EVP_EncryptInit_ex(ctx, nullptr, nullptr, reinterpret_cast<const unsigned char*>(chave_.constData()), reinterpret_cast<const unsigned char*>(iv.constData()));

    EVP_EncryptUpdate(ctx, reinterpret_cast<unsigned char*>(ciphertext.data()), &len, reinterpret_cast<const unsigned char*>(plaintext.constData()), static_cast<int>(plaintext.size()));

    int finalLen = 0;
    EVP_EncryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(ciphertext.data()) + len, &finalLen);
    ciphertext.resize(len + finalLen); // GCM: sem padding, mas resize garante tamanho correto

    EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, TAG_SIZE, tag);
    EVP_CIPHER_CTX_free(ctx);

    // Formato final: IV (12) + TAG (16) + Ciphertext
    QByteArray result;
    result.append(iv);
    result.append(reinterpret_cast<const char*>(tag), TAG_SIZE);
    result.append(ciphertext);
    return result;
}

QString Criptografia::descriptografarTexto(const QByteArray& dados) {
    if (dados.size() < IV_SIZE + TAG_SIZE) return QString();

    QByteArray iv = dados.left(IV_SIZE);
    QByteArray tag = dados.mid(IV_SIZE, TAG_SIZE);
    QByteArray ciphertext = dados.mid(IV_SIZE + TAG_SIZE);

    QByteArray plaintext(ciphertext.size(), 0);
    int len = 0;
    int plaintext_len = 0;

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr);
    EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, IV_SIZE, nullptr);
    EVP_DecryptInit_ex(ctx, nullptr, nullptr, reinterpret_cast<const unsigned char*>(chave_.constData()), reinterpret_cast<const unsigned char*>(iv.constData()));

    EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char*>(plaintext.data()), &len, reinterpret_cast<const unsigned char*>(ciphertext.constData()), static_cast<int>(ciphertext.size()));
    plaintext_len = len;

    EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, TAG_SIZE, const_cast<unsigned char*>(reinterpret_cast<const unsigned char*>(tag.constData())));
    
    int ret = EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(plaintext.data()) + len, &len);
    EVP_CIPHER_CTX_free(ctx);

    if (ret > 0) {
        plaintext_len += len;
        plaintext.resize(plaintext_len);
        return QString::fromUtf8(plaintext);
    } else {
        qWarning() << "Criptografia: Falha na autenticação GCM (Tag inválida)";
        return QString();
    }
}

bool Criptografia::criptografarArquivo(const QString& origem, const QString& destino) {
    QFile fIn(origem);
    if (!fIn.open(QFile::ReadOnly)) return false;
    
    QByteArray content = fIn.readAll();
    fIn.close();

    QByteArray enc = criptografarTexto(QString::fromUtf8(content)); // Funciona para binário também
    
    QFile fOut(destino);
    if (!fOut.open(QFile::WriteOnly)) return false;
    fOut.write(enc);
    fOut.close();
    
    return true;
}

QByteArray Criptografia::descriptografarArquivo(const QString& caminho) {
    QFile f(caminho);
    if (!f.open(QFile::ReadOnly)) return QByteArray();
    
    QByteArray enc = f.readAll();
    f.close();
    
    QString plain = descriptografarTexto(enc);
    return plain.toUtf8();
}
