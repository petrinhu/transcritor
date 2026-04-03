/****************************************************************************
** Meta object code from reading C++ file 'processador_comandos.hpp'
**
** Created by: The Qt Meta Object Compiler version 69 (Qt 6.10.2)
**
** WARNING! All changes made in this file will be lost!
*****************************************************************************/

#include "../../../include/middleware/processador_comandos.hpp"
#include <QtCore/qmetatype.h>

#include <QtCore/qtmochelpers.h>

#include <memory>


#include <QtCore/qxptype_traits.h>
#if !defined(Q_MOC_OUTPUT_REVISION)
#error "The header file 'processador_comandos.hpp' doesn't include <QObject>."
#elif Q_MOC_OUTPUT_REVISION != 69
#error "This file was generated using the moc from 6.10.2. It"
#error "cannot be used with the include files from this version of Qt."
#error "(The moc has changed too much.)"
#endif

#ifndef Q_CONSTINIT
#define Q_CONSTINIT
#endif

QT_WARNING_PUSH
QT_WARNING_DISABLE_DEPRECATED
QT_WARNING_DISABLE_GCC("-Wuseless-cast")
namespace {
struct qt_meta_tag_ZN19ProcessadorComandosE_t {};
} // unnamed namespace

template <> constexpr inline auto ProcessadorComandos::qt_create_metaobjectdata<qt_meta_tag_ZN19ProcessadorComandosE_t>()
{
    namespace QMC = QtMocConstants;
    QtMocHelpers::StringRefStorage qt_stringData {
        "ProcessadorComandos",
        "comandoLimparSolicitado",
        "",
        "comandoCopiarSolicitado",
        "comandoSalvarSolicitado",
        "pausarSolicitado",
        "continuarSolicitado",
        "apagarUltimaSolicitado",
        "ajudaSolicitada"
    };

    QtMocHelpers::UintData qt_methods {
        // Signal 'comandoLimparSolicitado'
        QtMocHelpers::SignalData<void()>(1, 2, QMC::AccessPublic, QMetaType::Void),
        // Signal 'comandoCopiarSolicitado'
        QtMocHelpers::SignalData<void()>(3, 2, QMC::AccessPublic, QMetaType::Void),
        // Signal 'comandoSalvarSolicitado'
        QtMocHelpers::SignalData<void()>(4, 2, QMC::AccessPublic, QMetaType::Void),
        // Signal 'pausarSolicitado'
        QtMocHelpers::SignalData<void()>(5, 2, QMC::AccessPublic, QMetaType::Void),
        // Signal 'continuarSolicitado'
        QtMocHelpers::SignalData<void()>(6, 2, QMC::AccessPublic, QMetaType::Void),
        // Signal 'apagarUltimaSolicitado'
        QtMocHelpers::SignalData<void()>(7, 2, QMC::AccessPublic, QMetaType::Void),
        // Signal 'ajudaSolicitada'
        QtMocHelpers::SignalData<void()>(8, 2, QMC::AccessPublic, QMetaType::Void),
    };
    QtMocHelpers::UintData qt_properties {
    };
    QtMocHelpers::UintData qt_enums {
    };
    return QtMocHelpers::metaObjectData<ProcessadorComandos, qt_meta_tag_ZN19ProcessadorComandosE_t>(QMC::MetaObjectFlag{}, qt_stringData,
            qt_methods, qt_properties, qt_enums);
}
Q_CONSTINIT const QMetaObject ProcessadorComandos::staticMetaObject = { {
    QMetaObject::SuperData::link<QObject::staticMetaObject>(),
    qt_staticMetaObjectStaticContent<qt_meta_tag_ZN19ProcessadorComandosE_t>.stringdata,
    qt_staticMetaObjectStaticContent<qt_meta_tag_ZN19ProcessadorComandosE_t>.data,
    qt_static_metacall,
    nullptr,
    qt_staticMetaObjectRelocatingContent<qt_meta_tag_ZN19ProcessadorComandosE_t>.metaTypes,
    nullptr
} };

void ProcessadorComandos::qt_static_metacall(QObject *_o, QMetaObject::Call _c, int _id, void **_a)
{
    auto *_t = static_cast<ProcessadorComandos *>(_o);
    if (_c == QMetaObject::InvokeMetaMethod) {
        switch (_id) {
        case 0: _t->comandoLimparSolicitado(); break;
        case 1: _t->comandoCopiarSolicitado(); break;
        case 2: _t->comandoSalvarSolicitado(); break;
        case 3: _t->pausarSolicitado(); break;
        case 4: _t->continuarSolicitado(); break;
        case 5: _t->apagarUltimaSolicitado(); break;
        case 6: _t->ajudaSolicitada(); break;
        default: ;
        }
    }
    if (_c == QMetaObject::IndexOfMethod) {
        if (QtMocHelpers::indexOfMethod<void (ProcessadorComandos::*)()>(_a, &ProcessadorComandos::comandoLimparSolicitado, 0))
            return;
        if (QtMocHelpers::indexOfMethod<void (ProcessadorComandos::*)()>(_a, &ProcessadorComandos::comandoCopiarSolicitado, 1))
            return;
        if (QtMocHelpers::indexOfMethod<void (ProcessadorComandos::*)()>(_a, &ProcessadorComandos::comandoSalvarSolicitado, 2))
            return;
        if (QtMocHelpers::indexOfMethod<void (ProcessadorComandos::*)()>(_a, &ProcessadorComandos::pausarSolicitado, 3))
            return;
        if (QtMocHelpers::indexOfMethod<void (ProcessadorComandos::*)()>(_a, &ProcessadorComandos::continuarSolicitado, 4))
            return;
        if (QtMocHelpers::indexOfMethod<void (ProcessadorComandos::*)()>(_a, &ProcessadorComandos::apagarUltimaSolicitado, 5))
            return;
        if (QtMocHelpers::indexOfMethod<void (ProcessadorComandos::*)()>(_a, &ProcessadorComandos::ajudaSolicitada, 6))
            return;
    }
}

const QMetaObject *ProcessadorComandos::metaObject() const
{
    return QObject::d_ptr->metaObject ? QObject::d_ptr->dynamicMetaObject() : &staticMetaObject;
}

void *ProcessadorComandos::qt_metacast(const char *_clname)
{
    if (!_clname) return nullptr;
    if (!strcmp(_clname, qt_staticMetaObjectStaticContent<qt_meta_tag_ZN19ProcessadorComandosE_t>.strings))
        return static_cast<void*>(this);
    return QObject::qt_metacast(_clname);
}

int ProcessadorComandos::qt_metacall(QMetaObject::Call _c, int _id, void **_a)
{
    _id = QObject::qt_metacall(_c, _id, _a);
    if (_id < 0)
        return _id;
    if (_c == QMetaObject::InvokeMetaMethod) {
        if (_id < 7)
            qt_static_metacall(this, _c, _id, _a);
        _id -= 7;
    }
    if (_c == QMetaObject::RegisterMethodArgumentMetaType) {
        if (_id < 7)
            *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType();
        _id -= 7;
    }
    return _id;
}

// SIGNAL 0
void ProcessadorComandos::comandoLimparSolicitado()
{
    QMetaObject::activate(this, &staticMetaObject, 0, nullptr);
}

// SIGNAL 1
void ProcessadorComandos::comandoCopiarSolicitado()
{
    QMetaObject::activate(this, &staticMetaObject, 1, nullptr);
}

// SIGNAL 2
void ProcessadorComandos::comandoSalvarSolicitado()
{
    QMetaObject::activate(this, &staticMetaObject, 2, nullptr);
}

// SIGNAL 3
void ProcessadorComandos::pausarSolicitado()
{
    QMetaObject::activate(this, &staticMetaObject, 3, nullptr);
}

// SIGNAL 4
void ProcessadorComandos::continuarSolicitado()
{
    QMetaObject::activate(this, &staticMetaObject, 4, nullptr);
}

// SIGNAL 5
void ProcessadorComandos::apagarUltimaSolicitado()
{
    QMetaObject::activate(this, &staticMetaObject, 5, nullptr);
}

// SIGNAL 6
void ProcessadorComandos::ajudaSolicitada()
{
    QMetaObject::activate(this, &staticMetaObject, 6, nullptr);
}
QT_WARNING_POP
