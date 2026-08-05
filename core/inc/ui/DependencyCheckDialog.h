#pragma once

#include "CmakeLibraryCreator_base.h"
#include "DependencyCmakeChecker.h"

#include <QWidget>
#include <QVector>

class QTreeWidget;
class QTreeWidgetItem;
class QPlainTextEdit;
class QLabel;
class QPushButton;
class QSplitter;

namespace CLC
{
	class DependencyCheckDialog : public QWidget
	{
		Q_OBJECT
	public:
		explicit DependencyCheckDialog(QWidget* parent = nullptr);

		void setResults(const QVector<DependencyCmakeCheckResult>& results);

	signals:
		void refreshRequested();

	private slots:
		void onSelectionChanged();
		void onCopyTemplateToRepoClicked();
		void onRefreshClicked();

	private:
		void rebuildTree();
		void updateSummaryLabel();
		void showDiffFor(const DependencyCmakeCheckResult& r);
		void clearDiffPanes();
		void applyDiffHighlight(const QString& leftText, const QString& rightText);

		QVector<DependencyCmakeCheckResult> m_results;

		QLabel* m_summaryLabel = nullptr;
		QTreeWidget* m_tree = nullptr;
		QSplitter* m_splitter = nullptr;
		QPlainTextEdit* m_leftPane = nullptr;
		QPlainTextEdit* m_rightPane = nullptr;
		QLabel* m_leftLabel = nullptr;
		QLabel* m_rightLabel = nullptr;
		QLabel* m_infoLabel = nullptr;
		QPushButton* m_copyButton = nullptr;
		QPushButton* m_refreshButton = nullptr;
		QPushButton* m_closeButton = nullptr;

		bool m_syncingScroll = false;
	};
}
