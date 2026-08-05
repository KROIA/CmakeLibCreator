#include "DependencyCmakeChecker.h"
#include "Resources.h"
#include "Utilities.h"
#include "Logging.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>

namespace CLC
{
	namespace
	{
		Log::LogObject& logger()
		{
			static Log::LogObject l("DependencyCmakeChecker");
			return l;
		}

		bool readFileBytes(const QString& path, QString& out)
		{
			QFile f(path);
			if (!f.open(QIODevice::ReadOnly))
				return false;
			out = QString::fromUtf8(f.readAll());
			f.close();
			return true;
		}

		QString normalizeEndings(const QString& in)
		{
			QString s = in;
			s.replace("\r\n", "\n");
			s.replace('\r', '\n');
			return s;
		}
	}

	QString DependencyCmakeChecker::statusText(DependencyCmakeCheckResult::Status s)
	{
		switch (s)
		{
		case DependencyCmakeCheckResult::Status::Ok: return "OK";
		case DependencyCmakeCheckResult::Status::Different: return "Different";
		case DependencyCmakeCheckResult::Status::MissingInTemplate: return "Missing in template branch";
		case DependencyCmakeCheckResult::Status::MissingInRepo: return "Missing in repo";
		case DependencyCmakeCheckResult::Status::RepoNotOnDisk: return "Repo folder not found";
		case DependencyCmakeCheckResult::Status::LibraryNameUnreadable: return "LIBRARY_NAME unreadable";
		}
		return "?";
	}

	DependencyCmakeCheckResult DependencyCmakeChecker::runCheckFor(const QString& repoPath)
	{
		DependencyCmakeCheckResult r;
		r.repoPath = repoPath;
		r.repoName = QDir(repoPath).dirName();

		if (!QFileInfo::exists(repoPath))
		{
			r.status = DependencyCmakeCheckResult::Status::RepoNotOnDisk;
			return r;
		}

		const QString cmakeListsPath = repoPath + "/CMakeLists.txt";
		const QVector<QString> lines = Utilities::getFileContents(cmakeListsPath);
		QString libName;
		if (!Utilities::readCmakeVariable(lines, "LIBRARY_NAME", libName) || libName.isEmpty())
		{
			r.status = DependencyCmakeCheckResult::Status::LibraryNameUnreadable;
			logger().logWarning(("Could not read LIBRARY_NAME from " + cmakeListsPath).toStdString());
			return r;
		}
		r.libraryName = libName;

		const QString depDir = Resources::getDependenciesAbsSourcePath();
		r.repoCmakePath = repoPath + "/" + libName + ".cmake";
		r.templateCmakePath = depDir + "/" + libName + ".cmake";

		const bool repoExists = QFileInfo::exists(r.repoCmakePath);
		const bool templateExists = QFileInfo::exists(r.templateCmakePath);

		if (!repoExists && !templateExists)
		{
			r.status = DependencyCmakeCheckResult::Status::MissingInRepo;
			return r;
		}
		if (!repoExists)
		{
			readFileBytes(r.templateCmakePath, r.templateContents);
			r.status = DependencyCmakeCheckResult::Status::MissingInRepo;
			return r;
		}
		if (!templateExists)
		{
			readFileBytes(r.repoCmakePath, r.repoContents);
			r.status = DependencyCmakeCheckResult::Status::MissingInTemplate;
			return r;
		}

		readFileBytes(r.repoCmakePath, r.repoContents);
		readFileBytes(r.templateCmakePath, r.templateContents);

		if (normalizeEndings(r.repoContents) == normalizeEndings(r.templateContents))
		{
			r.status = DependencyCmakeCheckResult::Status::Ok;
			r.repoContents.clear();
			r.templateContents.clear();
		}
		else
		{
			r.status = DependencyCmakeCheckResult::Status::Different;
		}
		return r;
	}

	QVector<DependencyCmakeCheckResult> DependencyCmakeChecker::runCheck()
	{
		QVector<DependencyCmakeCheckResult> results;
		const auto& projects = Resources::getLoadSaveProjects().projects;
		results.reserve(projects.size());
		for (const auto& e : projects)
			results.push_back(runCheckFor(e.path));
		return results;
	}

	bool DependencyCmakeChecker::copyTemplateToRepo(const DependencyCmakeCheckResult& r, QString* errorOut)
	{
		if (r.templateCmakePath.isEmpty() || !QFileInfo::exists(r.templateCmakePath))
		{
			if (errorOut) *errorOut = "Template file does not exist: " + r.templateCmakePath;
			logger().logError(("Template file missing: " + r.templateCmakePath).toStdString());
			return false;
		}
		if (r.repoCmakePath.isEmpty())
		{
			if (errorOut) *errorOut = "Repo cmake path is empty";
			return false;
		}
		QFile src(r.templateCmakePath);
		if (!src.open(QIODevice::ReadOnly))
		{
			if (errorOut) *errorOut = "Cannot open template file for reading";
			return false;
		}
		const QByteArray bytes = src.readAll();
		src.close();

		if (QFileInfo::exists(r.repoCmakePath))
			QFile::remove(r.repoCmakePath);

		QFile dst(r.repoCmakePath);
		if (!dst.open(QIODevice::WriteOnly | QIODevice::Truncate))
		{
			if (errorOut) *errorOut = "Cannot open repo file for writing: " + r.repoCmakePath;
			logger().logError(("Cannot write " + r.repoCmakePath).toStdString());
			return false;
		}
		const qint64 written = dst.write(bytes);
		dst.close();
		if (written != bytes.size())
		{
			if (errorOut) *errorOut = "Short write to repo cmake file";
			return false;
		}
		return true;
	}
}
