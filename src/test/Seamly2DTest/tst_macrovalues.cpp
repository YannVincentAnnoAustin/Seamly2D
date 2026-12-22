/******************************************************************************
 *   @file   tst_macrovalues.cpp
 **  @brief  Tests for reading and changing the values a basic block is calculated with.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "tst_macrovalues.h"

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "../vformat/macro_values.h"

namespace
{
const char *individualXml = R"(<?xml version="1.0" encoding="UTF-8"?>
<smis>
    <!--Measurements created with SeamlyMe.-->
    <version>0.3.4</version>
    <read-only>false</read-only>
    <notes>Test</notes>
    <unit>cm</unit>
    <pm_system>998</pm_system>
    <personal><family-name/><given-name/><birth-date>1800-01-01</birth-date><gender>unknown</gender><email/></personal>
    <body-measurements>
        <m name="@Tu" value="76" full_name="Taillenumfang"/>
        <m name="@Hu" value="100" full_name="Hüftumfang" description="an der stärksten Stelle"/>
        <m name="@Klasse" value="2" description="Passformklasse"/>
        <m name="@Zugabe_Tu" value="(@Klasse==1)*1+(@Klasse==2)*3"/>
        <m name="@Konstr_Tu" value="@Tu+@Zugabe_Tu" full_name="Konstruktionsmaß Tu"/>
        <m name="waist_circ" value="@Tu / 2"/>
        <m name="@kaputt" value="@gibt_es_nicht * 2"/>
    </body-measurements>
</smis>
)";

const char *multisizeXml = R"(<?xml version="1.0" encoding="UTF-8"?>
<smms>
    <version>0.4.5</version>
    <read-only>false</read-only>
    <notes/>
    <unit>mm</unit>
    <pm_system>51</pm_system>
    <size base="500"/>
    <height base="1760"/>
    <body-measurements>
        <m base="1760" height_increase="60" name="height" size_increase="0"/>
        <m base="1000" height_increase="0" name="bust_circ" size_increase="40" full_name="Bust"/>
    </body-measurements>
</smms>
)";

const char *blockXml = R"(<?xml version="1.0" encoding="UTF-8"?>
<pattern>
    <version>0.7.6</version>
    <unit>cm</unit>
    <description>Ein Grundschnitt</description>
    <notes/>
    <patternName>Rock</patternName>
    <measurements>../masse/gr38.smis</measurements>
    <variables>
        <variable name="#M_Tu" formula="(@Tu&gt;0)*@Konstr_Tu+(@Tu&lt;=0)*70" description="Mass oder Ersatzwert"/>
        <variable name="#TuH" formula="#M_Tu/2" description="halber Taillenumfang"/>
        <variable name="#Saum" formula="4" description="Saumzugabe"/>
    </variables>
    <draftBlock name="Rock vorn"><calculation/><modeling/><pieces/><groups/></draftBlock>
    <draftBlock name="Rock hinten"><calculation/><modeling/><pieces/><groups/></draftBlock>
</pattern>
)";

QString write(const QTemporaryDir &dir, const QString &name, const char *content)
{
    const QString path = dir.filePath(name);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
    {
        file.write(content);
    }
    return path;
}

QByteArray bytes(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

MacroValue *find(QVector<MacroValue> &values, const QString &name)
{
    for (MacroValue &item : values)
    {
        if (item.name == name)
        {
            return &item;
        }
    }
    return nullptr;
}

void edit(QVector<MacroValue> &values, const QString &name, const QString &number)
{
    MacroValue *item = find(values, name);
    QVERIFY(item != nullptr);
    item->formula = number;
    item->edited = true;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TST_MacroValues::TST_MacroValues(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::readsIndividualMeasurements() const
{
    QTemporaryDir dir;
    const MacroValues::Measurements m = MacroValues::readMeasurements(write(dir, "m.smis", individualXml));
    QVERIFY2(m.error.isEmpty(), qUtf8Printable(m.error));
    QCOMPARE(m.kind, MacroValues::Kind::Individual);
    QCOMPARE(m.unit, QStringLiteral("cm"));
    QCOMPARE(m.values.size(), 7);
    QCOMPARE(m.values.at(0).name, QStringLiteral("@Tu"));
    QCOMPARE(m.values.at(0).formula, QStringLiteral("76"));
    QCOMPARE(m.values.at(0).description, QStringLiteral("Taillenumfang"));
    QCOMPARE(m.values.at(1).description, QString::fromUtf8("Hüftumfang - an der stärksten Stelle"));
    QCOMPARE(m.values.at(2).description, QStringLiteral("Passformklasse"));
    QCOMPARE(m.values.at(4).formula, QStringLiteral("@Tu+@Zugabe_Tu"));
    QVERIFY(!m.values.at(0).edited);

    // Files of the older program have another root element and the same measurements.
    QByteArray old(individualXml);
    old.replace("<smis>", "<vit>").replace("</smis>", "</vit>");
    const MacroValues::Measurements vit = MacroValues::readMeasurements(write(dir, "m.vit", old.constData()));
    QCOMPARE(vit.kind, MacroValues::Kind::Individual);
    QCOMPARE(vit.values.size(), 7);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::readsMultisizeBaseValues() const
{
    QTemporaryDir dir;
    MacroValues::Measurements m = MacroValues::readMeasurements(write(dir, "m.smms", multisizeXml));
    QVERIFY2(m.error.isEmpty(), qUtf8Printable(m.error));
    QCOMPARE(m.kind, MacroValues::Kind::Multisize);
    QCOMPARE(m.unit, QStringLiteral("mm"));
    QCOMPARE(m.baseSize, 500);
    QCOMPARE(m.baseHeight, 1760);
    QCOMPARE(m.values.size(), 2);
    QCOMPARE(m.values.at(1).name, QStringLiteral("bust_circ"));
    QCOMPARE(m.values.at(1).formula, QStringLiteral("1000"));
    MacroValues::Block none;
    MacroValues::calculate(m, none);
    QCOMPARE(m.values.at(1).value, 1000.0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::refusesOtherFiles() const
{
    QTemporaryDir dir;
    QVERIFY(!MacroValues::readMeasurements(dir.filePath("missing.smis")).error.isEmpty());
    QVERIFY(!MacroValues::readMeasurements(write(dir, "p.smis", blockXml)).error.isEmpty());
    QVERIFY(!MacroValues::readMeasurements(write(dir, "broken.smis", "<smis><unit>cm</un")).error.isEmpty());
    QVERIFY(!MacroValues::readBlock(dir.filePath("missing.sm2d")).error.isEmpty());
    QVERIFY(!MacroValues::readBlock(write(dir, "m.sm2d", individualXml)).error.isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::readsBlock() const
{
    QTemporaryDir dir;
    const QString path = write(dir, "blocks/rock.sm2d", blockXml);
    const MacroValues::Block block = MacroValues::readBlock(path);
    QVERIFY2(block.error.isEmpty(), qUtf8Printable(block.error));
    QCOMPARE(block.patternName, QStringLiteral("Rock"));
    QCOMPARE(block.description, QStringLiteral("Ein Grundschnitt"));
    QCOMPARE(block.unit, QStringLiteral("cm"));
    QCOMPARE(block.measurementLink, QStringLiteral("../masse/gr38.smis"));
    // The link counts from the folder of the pattern file.
    QCOMPARE(block.measurementFile, QDir::cleanPath(dir.filePath("masse/gr38.smis")));
    QCOMPARE(block.draftBlocks, QStringList({QStringLiteral("Rock vorn"), QStringLiteral("Rock hinten")}));
    QCOMPARE(block.variables.size(), 3);
    QCOMPARE(block.variables.at(1).name, QStringLiteral("#TuH"));
    QCOMPARE(block.variables.at(1).formula, QStringLiteral("#M_Tu/2"));
    QCOMPARE(block.variables.at(1).description, QStringLiteral("halber Taillenumfang"));

    // A pattern without a link and without variables.
    const MacroValues::Block plain =
        MacroValues::readBlock(write(dir, "plain.sm2d", "<pattern><unit>mm</unit><measurements/></pattern>"));
    QVERIFY(plain.error.isEmpty());
    QVERIFY(plain.measurementFile.isEmpty());
    QVERIFY(plain.variables.isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::calculatesInFileOrder() const
{
    QTemporaryDir dir;
    MacroValues::Measurements m = MacroValues::readMeasurements(write(dir, "m.smis", individualXml));
    MacroValues::Block block = MacroValues::readBlock(write(dir, "rock.sm2d", blockXml));
    MacroValues::calculate(m, block);

    QCOMPARE(find(m.values, "@Tu")->value, 76.0);
    QCOMPARE(find(m.values, "@Zugabe_Tu")->value, 3.0);
    QCOMPARE(find(m.values, "@Konstr_Tu")->value, 79.0);
    QCOMPARE(find(m.values, "waist_circ")->value, 38.0);
    QVERIFY(find(m.values, "@Konstr_Tu")->ok);
    // A formula that can not be calculated is marked, the others are not affected.
    QVERIFY(!find(m.values, "@kaputt")->ok);

    QCOMPARE(find(block.variables, "#M_Tu")->value, 79.0);
    QCOMPARE(find(block.variables, "#TuH")->value, 39.5);
    QCOMPARE(find(block.variables, "#Saum")->value, 4.0);

    // After an edit everything that depends on it follows.
    edit(m.values, "@Klasse", "1");
    MacroValues::calculate(m, block);
    QCOMPARE(find(m.values, "@Konstr_Tu")->value, 77.0);
    QCOMPARE(find(block.variables, "#TuH")->value, 38.5);
    edit(block.variables, "#M_Tu", "90");
    MacroValues::calculate(m, block);
    QCOMPARE(find(block.variables, "#TuH")->value, 45.0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::measurementsReachVariablesInPatternUnit() const
{
    QTemporaryDir dir;
    QByteArray mm(individualXml);
    mm.replace("<unit>cm</unit>", "<unit>mm</unit>");
    MacroValues::Measurements m = MacroValues::readMeasurements(write(dir, "m.smis", mm.constData()));
    MacroValues::Block block = MacroValues::readBlock(write(dir, "rock.sm2d", blockXml)); // cm
    MacroValues::calculate(m, block);
    // 76 mm waist plus 3 mm: the pattern sees 7.9 cm. The table shows the file's own unit.
    QCOMPARE(find(m.values, "@Konstr_Tu")->value, 79.0);
    QCOMPARE(find(block.variables, "#M_Tu")->value, 7.9);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::numberFromInput_data() const
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<bool>("valid");
    QTest::addColumn<QString>("number");

    QTest::newRow("integer") << "88" << true << "88";
    QTest::newRow("point") << "88.5" << true << "88.5";
    QTest::newRow("comma") << "88,5" << true << "88.5";
    QTest::newRow("spaces") << "  7,25 " << true << "7.25";
    QTest::newRow("negative") << "-1,5" << true << "-1.5";
    QTest::newRow("zero") << "0" << true << "0";
    QTest::newRow("empty") << "" << false << "";
    QTest::newRow("word") << "viel" << false << "";
    QTest::newRow("formula") << "@Tu+2" << false << "";
    QTest::newRow("thousands") << "1.000,5" << false << "";
    QTest::newRow("nan") << "nan" << false << "";
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::numberFromInput() const
{
    QFETCH(QString, input);
    QFETCH(bool, valid);
    QFETCH(QString, number);

    QString result;
    QCOMPARE(MacroValues::numberFromInput(input, result), valid);
    if (valid)
    {
        QCOMPARE(result, number);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::copyHoldsEditedValuesAsNumbers() const
{
    QTemporaryDir dir;
    const QString source = write(dir, "m.smis", individualXml);
    MacroValues::Measurements m = MacroValues::readMeasurements(source);
    edit(m.values, "@Tu", "80.5");
    edit(m.values, "@Konstr_Tu", "90");
    QCOMPARE(MacroValues::editedNames(m.values), QStringList({QStringLiteral("@Tu"), QStringLiteral("@Konstr_Tu")}));

    const QString copy = dir.filePath("copy.smis");
    QString error;
    QVERIFY2(MacroValues::writeMeasurementCopy(source, copy, m, &error), qUtf8Printable(error));

    MacroValues::Measurements written = MacroValues::readMeasurements(copy);
    QVERIFY2(written.error.isEmpty(), qUtf8Printable(written.error));
    QCOMPARE(written.values.size(), m.values.size());
    QCOMPARE(find(written.values, "@Tu")->formula, QStringLiteral("80.5"));
    QCOMPARE(find(written.values, "@Konstr_Tu")->formula, QStringLiteral("90"));
    // everything else is as in the original, formulas included
    QCOMPARE(find(written.values, "@Hu")->formula, QStringLiteral("100"));
    QCOMPARE(find(written.values, "@Zugabe_Tu")->formula, QStringLiteral("(@Klasse==1)*1+(@Klasse==2)*3"));
    QCOMPARE(find(written.values, "@Hu")->description, QString::fromUtf8("Hüftumfang - an der stärksten Stelle"));
    QCOMPARE(written.unit, QStringLiteral("cm"));

    // The copy is a complete measurement file: the same elements in the same order.
    QDomDocument a;
    QDomDocument b;
    QVERIFY(a.setContent(bytes(source)));
    QVERIFY(b.setContent(bytes(copy)));
    QCOMPARE(b.documentElement().tagName(), QStringLiteral("smis"));
    QCOMPARE(b.documentElement().firstChildElement("version").text(), QStringLiteral("0.3.4"));
    QCOMPARE(b.elementsByTagName("*").size(), a.elementsByTagName("*").size());
    QVERIFY(bytes(copy).startsWith("<?xml"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::dependentMeasurementsFollowInTheCopy() const
{
    QTemporaryDir dir;
    const QString source = write(dir, "m.smis", individualXml);
    MacroValues::Measurements m = MacroValues::readMeasurements(source);
    edit(m.values, "@Tu", "80");
    const QString copy = dir.filePath("copy.smis");
    QVERIFY(MacroValues::writeMeasurementCopy(source, copy, m, nullptr));

    MacroValues::Measurements written = MacroValues::readMeasurements(copy);
    MacroValues::Block none;
    MacroValues::calculate(written, none);
    QCOMPARE(find(written.values, "@Konstr_Tu")->value, 83.0);
    QCOMPARE(find(written.values, "waist_circ")->value, 40.0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::multisizeFileIsCopiedUnchanged() const
{
    QTemporaryDir dir;
    const QString source = write(dir, "m.smms", multisizeXml);
    MacroValues::Measurements m = MacroValues::readMeasurements(source);
    edit(m.values, "bust_circ", "1234"); // the window does not allow it; were it to happen, it changes nothing
    const QString copy = dir.filePath("copy.smms");
    QString error;
    QVERIFY2(MacroValues::writeMeasurementCopy(source, copy, m, &error), qUtf8Printable(error));
    QCOMPARE(bytes(copy), bytes(source));
    // A second copy over the first one works, too.
    QVERIFY(MacroValues::writeMeasurementCopy(source, copy, m, &error));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::blockCopyChangesOnlyEditedVariables() const
{
    QTemporaryDir dir;
    const QString source = write(dir, "rock.sm2d", blockXml);
    MacroValues::Block block = MacroValues::readBlock(source);
    edit(block.variables, "#Saum", "2.5");
    const QString copy = dir.filePath("copy.sm2d");
    QString error;
    QVERIFY2(MacroValues::writeBlockCopy(source, copy, block, &error), qUtf8Printable(error));

    const MacroValues::Block written = MacroValues::readBlock(copy);
    QVERIFY2(written.error.isEmpty(), qUtf8Printable(written.error));
    QCOMPARE(written.variables.size(), 3);
    QCOMPARE(written.variables.at(2).formula, QStringLiteral("2.5"));
    QCOMPARE(written.variables.at(0).formula, QStringLiteral("(@Tu>0)*@Konstr_Tu+(@Tu<=0)*70"));
    QCOMPARE(written.variables.at(1).formula, QStringLiteral("#M_Tu/2"));
    QCOMPARE(written.draftBlocks, block.draftBlocks);
    QCOMPARE(written.measurementLink, block.measurementLink);

    // Nowhere to write: an error, not a crash.
    QVERIFY(!MacroValues::writeBlockCopy(source, dir.filePath("no/such/folder/copy.sm2d"), block, &error));
    QVERIFY(!error.isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_MacroValues::originalsAreNeverChanged() const
{
    QTemporaryDir dir;
    const QString measurements = write(dir, "m.smis", individualXml);
    const QString pattern = write(dir, "rock.sm2d", blockXml);
    QFile::setPermissions(measurements, QFileDevice::ReadOwner);
    QFile::setPermissions(pattern, QFileDevice::ReadOwner);
    const QByteArray measurementBytes = bytes(measurements);
    const QByteArray patternBytes = bytes(pattern);

    MacroValues::Measurements m = MacroValues::readMeasurements(measurements);
    MacroValues::Block block = MacroValues::readBlock(pattern);
    MacroValues::calculate(m, block);
    edit(m.values, "@Tu", "99");
    edit(block.variables, "#Saum", "9");
    QString error;
    QVERIFY2(MacroValues::writeMeasurementCopy(measurements, dir.filePath("c.smis"), m, &error), qUtf8Printable(error));
    QVERIFY2(MacroValues::writeBlockCopy(pattern, dir.filePath("c.sm2d"), block, &error), qUtf8Printable(error));

    QCOMPARE(bytes(measurements), measurementBytes);
    QCOMPARE(bytes(pattern), patternBytes);
    // The copies can be written to although the originals are read-only.
    QVERIFY(QFileInfo(dir.filePath("c.smis")).isWritable());
    QVERIFY(QFileInfo(dir.filePath("c.sm2d")).isWritable());
}
