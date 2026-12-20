#pragma once

#include <QString>
#include <QMap>

inline QString teamLogoResource(const QString &team)
{
    static const QMap<QString, QString> logos = {
        {QStringLiteral("Адмирал"), QStringLiteral(":/teams/admiral.png")},
        {QStringLiteral("Ак Барс"), QStringLiteral(":/teams/akbars.png")},
        {QStringLiteral("Амур"), QStringLiteral(":/teams/amur.png")},
        {QStringLiteral("Авангард"), QStringLiteral(":/teams/avangard.png")},
        {QStringLiteral("Автомобилист"), QStringLiteral(":/teams/avtomobilist.png")},
        {QStringLiteral("Барыс"), QStringLiteral(":/teams/baris.png")},
        {QStringLiteral("ЦСКА"), QStringLiteral(":/teams/cska.png")},
        {QStringLiteral("Динамо Мн"), QStringLiteral(":/teams/dinamo_minsk.png")},
        {QStringLiteral("Динамо М"), QStringLiteral(":/teams/dinamo_moscow.png")},
        {QStringLiteral("Драконы"), QStringLiteral(":/teams/dragons.png")},
        {QStringLiteral("Лада"), QStringLiteral(":/teams/lada.png")},
        {QStringLiteral("Локомотив"), QStringLiteral(":/teams/lokomotiv.png")},
        {QStringLiteral("Металлург Мг"), QStringLiteral(":/teams/metallurg_mg.png")},
        {QStringLiteral("Нефтехимик"), QStringLiteral(":/teams/neftekhimik.png")},
        {QStringLiteral("Салават Юлаев"), QStringLiteral(":/teams/salavat_ulaev.png")},
        {QStringLiteral("Северсталь"), QStringLiteral(":/teams/severstal.png")},
        {QStringLiteral("Сибирь"), QStringLiteral(":/teams/sibir.png")},
        {QStringLiteral("СКА"), QStringLiteral(":/teams/ska.png")},
        {QStringLiteral("ХК Сочи"), QStringLiteral(":/teams/sochi.png")},
        {QStringLiteral("Спартак"), QStringLiteral(":/teams/spartak.png")},
        {QStringLiteral("Торпедо"), QStringLiteral(":/teams/torpedo.png")},
        {QStringLiteral("Трактор"), QStringLiteral(":/teams/traktor.png")}
    };

    return logos.value(team);
}
