#pragma once

#include "CmakeLibraryCreator_base.h"
#include <QString>
#include <QVector>

namespace CLC
{
	struct DependencyCmakeCheckResult
	{
		enum class Status
		{
			Ok,
			Different,
			MissingInTemplate,
			MissingInRepo,
			RepoNotOnDisk,
			LibraryNameUnreadable
		};
		QString repoPath;
		QString repoName;
		QString libraryName;
		QString repoCmakePath;
		QString templateCmakePath;
		Status status = Status::Ok;
		QString repoContents;
		QString templateContents;
	};

	class DependencyCmakeChecker
	{
	public:
		static QVector<DependencyCmakeCheckResult> runCheck();
		static DependencyCmakeCheckResult runCheckFor(const QString& repoPath);
		static bool copyTemplateToRepo(const DependencyCmakeCheckResult& r, QString* errorOut = nullptr);

		static QString statusText(DependencyCmakeCheckResult::Status s);
	};
}
