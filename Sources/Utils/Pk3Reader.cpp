//======================================================================================================================
// Project: DoomRunner
//----------------------------------------------------------------------------------------------------------------------
// Author:      Jan Broz (Youda008)
// Description: pk3 file parsing and information extraction
//======================================================================================================================

#include "Pk3Reader.hpp"

#include "ZipReader.hpp"

#include <QRegularExpression>
#include <QSet>


namespace doom {


//======================================================================================================================
// JSON serialization

void Pk3Info::serialize( QJsonObject & jsPk3Info ) const
{
	jsPk3Info["map_info"] = mapInfo.serialize();
}

void Pk3Info::deserialize( const JsonObjectCtx & jsPk3Info )
{
	if (JsonObjectCtx jsMapInfo = jsPk3Info.getObject( "map_info" ))
		mapInfo.deserialize( jsMapInfo );
}


//======================================================================================================================
// public API

static constexpr int maxIncludeDepth = 4;

//----------------------------------------------------------------------------------------------------------------------

/// Appends the content of a MAPINFO file and of all the files it includes into one blob.
/** Some MAPINFO files (eg. those made by WadSmoosh) contain nothing but 'include' directives
  * pointing to other files within the same pk3, where the map definitions actually live. */
static void appendMapInfoWithIncludes( const QString & zipFilePath, const QByteArray & mapInfoContent,
                                       int depth, QSet< QString > & includedPaths, QByteArray & result )
{
	result += mapInfoContent;

	if (depth >= maxIncludeDepth)
		return;  // most likely a cyclic include

	static const QRegularExpression includeDirective( "^\\s*include\\s+\"?([^\"\\s]+)\"?",
		QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption );

	QRegularExpressionMatchIterator matchIt = includeDirective.globalMatch( QString::fromUtf8( mapInfoContent ) );
	while (matchIt.hasNext())
	{
		// the included paths are relative to the pk3 root
		const QString includedFile = matchIt.next().captured( 1 );

		auto includedContent = readOneOfFilesInsideZip( zipFilePath, { includedFile } );
		if (!includedContent)
			continue;  // the included file may be missing, other map definitions might still be there
		if (includedPaths.contains( includedFile ))
			continue;  // already included
		includedPaths.insert( includedFile );

		appendMapInfoWithIncludes( zipFilePath, *includedContent, depth + 1, includedPaths, result );
	}
}

//----------------------------------------------------------------------------------------------------------------------

UncertainPk3Info readPk3Info( const QString & filePath )
{
	UncertainPk3Info pk3Info;

	auto mapInfoContent = readOneOfFilesInsideZip( filePath, { "MAPINFO", "MAPINFO.txt" } );
	if (!mapInfoContent)
	{
		pk3Info.status = mapInfoContent.error();
		return pk3Info;
	}

	QByteArray expandedContent;
	QSet< QString > includedPaths;
	appendMapInfoWithIncludes( filePath, *mapInfoContent, 0, includedPaths, expandedContent );

	pk3Info.mapInfo = doom::parseMapInfo( expandedContent );

	pk3Info.status = !pk3Info.mapInfo.mapNames.isEmpty() ? ReadStatus::Success : ReadStatus::InfoNotPresent;
	return pk3Info;
}


} // namespace doom


FileInfoCache< doom::Pk3Info > g_cachedPk3Info( u"cachedPk3Info", doom::readPk3Info );
