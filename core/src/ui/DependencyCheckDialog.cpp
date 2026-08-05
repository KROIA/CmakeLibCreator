#include "ui/DependencyCheckDialog.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QPlainTextEdit>
#include <QLabel>
#include <QPushButton>
#include <QMessageBox>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QIcon>

namespace CLC
{
	namespace
	{
		QColor colorForStatus(DependencyCmakeCheckResult::Status s)
		{
			using S = DependencyCmakeCheckResult::Status;
			switch (s)
			{
			case S::Ok: return QColor("#2ecc40");
			case S::Different: return QColor("#ff851b");
			case S::MissingInTemplate: return QColor("#b10dc9");
			case S::MissingInRepo: return QColor("#ff4136");
			case S::RepoNotOnDisk: return QColor("#7f8c8d");
			case S::LibraryNameUnreadable: return QColor("#7f8c8d");
			}
			return QColor(Qt::black);
		}

		int statusOrder(DependencyCmakeCheckResult::Status s)
		{
			using S = DependencyCmakeCheckResult::Status;
			switch (s)
			{
			case S::Different: return 0;
			case S::MissingInRepo: return 1;
			case S::MissingInTemplate: return 2;
			case S::LibraryNameUnreadable: return 3;
			case S::RepoNotOnDisk: return 4;
			case S::Ok: return 5;
			}
			return 99;
		}

		// Line-level LCS. Returns per-line "same" flags for both sides.
		void computeLcsDiff(const QStringList& a, const QStringList& b,
			QVector<bool>& aSame, QVector<bool>& bSame)
		{
			const int n = a.size();
			const int m = b.size();
			aSame.fill(false, n);
			bSame.fill(false, m);
			if (n == 0 || m == 0)
				return;

			QVector<int> dp((n + 1) * (m + 1), 0);
			auto at = [&](int i, int j) -> int& { return dp[i * (m + 1) + j]; };

			for (int i = 1; i <= n; ++i)
			{
				for (int j = 1; j <= m; ++j)
				{
					if (a[i - 1] == b[j - 1])
						at(i, j) = at(i - 1, j - 1) + 1;
					else
						at(i, j) = std::max(at(i - 1, j), at(i, j - 1));
				}
			}
			int i = n, j = m;
			while (i > 0 && j > 0)
			{
				if (a[i - 1] == b[j - 1])
				{
					aSame[i - 1] = true;
					bSame[j - 1] = true;
					--i; --j;
				}
				else if (at(i - 1, j) >= at(i, j - 1))
					--i;
				else
					--j;
			}
		}
	}

	DependencyCheckDialog::DependencyCheckDialog(QWidget* parent)
		: QWidget(parent, Qt::Window)
	{
		setWindowTitle("Dependency cmake check");
		setWindowIcon(QIcon(":/icons/compare.png"));
		resize(1100, 700);

		auto* root = new QVBoxLayout(this);

		m_summaryLabel = new QLabel(this);
		m_summaryLabel->setStyleSheet("font-weight: bold;");
		root->addWidget(m_summaryLabel);

		auto* topButtons = new QHBoxLayout();
		m_refreshButton = new QPushButton(QIcon(":/icons/search.png"), "Refresh", this);
		topButtons->addWidget(m_refreshButton);
		topButtons->addStretch();
		root->addLayout(topButtons);

		m_splitter = new QSplitter(Qt::Vertical, this);

		m_tree = new QTreeWidget(m_splitter);
		m_tree->setColumnCount(4);
		m_tree->setHeaderLabels({ "Repository", "Library name", "Status", "Details" });
		m_tree->setRootIsDecorated(true);
		m_tree->setUniformRowHeights(true);
		m_tree->setSelectionBehavior(QAbstractItemView::SelectRows);
		m_splitter->addWidget(m_tree);

		auto* diffContainer = new QWidget(m_splitter);
		auto* diffLayout = new QVBoxLayout(diffContainer);
		diffLayout->setContentsMargins(0, 0, 0, 0);

		auto* labelRow = new QHBoxLayout();
		m_leftLabel = new QLabel("Repo:", diffContainer);
		m_rightLabel = new QLabel("Template:", diffContainer);
		labelRow->addWidget(m_leftLabel, 1);
		labelRow->addWidget(m_rightLabel, 1);
		diffLayout->addLayout(labelRow);

		auto* paneRow = new QHBoxLayout();
		m_leftPane = new QPlainTextEdit(diffContainer);
		m_leftPane->setReadOnly(true);
		m_leftPane->setLineWrapMode(QPlainTextEdit::NoWrap);
		QFont mono("Consolas");
		mono.setStyleHint(QFont::Monospace);
		m_leftPane->setFont(mono);
		m_rightPane = new QPlainTextEdit(diffContainer);
		m_rightPane->setReadOnly(true);
		m_rightPane->setLineWrapMode(QPlainTextEdit::NoWrap);
		m_rightPane->setFont(mono);
		paneRow->addWidget(m_leftPane, 1);
		paneRow->addWidget(m_rightPane, 1);
		diffLayout->addLayout(paneRow, 1);

		m_infoLabel = new QLabel(
			"If the library's copy is newer, update the template's dependency branch manually — "
			"no auto-update in that direction.", diffContainer);
		m_infoLabel->setWordWrap(true);
		m_infoLabel->setStyleSheet("color: #555;");
		diffLayout->addWidget(m_infoLabel);

		auto* actionRow = new QHBoxLayout();
		actionRow->addStretch();
		m_copyButton = new QPushButton("Copy template -> repo", diffContainer);
		m_copyButton->setEnabled(false);
		actionRow->addWidget(m_copyButton);
		diffLayout->addLayout(actionRow);

		m_splitter->addWidget(diffContainer);
		m_splitter->setStretchFactor(0, 1);
		m_splitter->setStretchFactor(1, 2);
		root->addWidget(m_splitter, 1);

		auto* bottomRow = new QHBoxLayout();
		bottomRow->addStretch();
		m_closeButton = new QPushButton("Close", this);
		bottomRow->addWidget(m_closeButton);
		root->addLayout(bottomRow);

		connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &DependencyCheckDialog::onSelectionChanged);
		connect(m_copyButton, &QPushButton::clicked, this, &DependencyCheckDialog::onCopyTemplateToRepoClicked);
		connect(m_refreshButton, &QPushButton::clicked, this, &DependencyCheckDialog::onRefreshClicked);
		connect(m_closeButton, &QPushButton::clicked, this, &QWidget::close);

		// Synced vertical scrollbars with re-entry guard.
		connect(m_leftPane->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) {
			if (m_syncingScroll) return;
			m_syncingScroll = true;
			m_rightPane->verticalScrollBar()->setValue(v);
			m_syncingScroll = false;
			});
		connect(m_rightPane->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) {
			if (m_syncingScroll) return;
			m_syncingScroll = true;
			m_leftPane->verticalScrollBar()->setValue(v);
			m_syncingScroll = false;
			});

		clearDiffPanes();
	}

	void DependencyCheckDialog::setResults(const QVector<DependencyCmakeCheckResult>& results)
	{
		m_results = results;
		rebuildTree();
		updateSummaryLabel();
		clearDiffPanes();
	}

	void DependencyCheckDialog::updateSummaryLabel()
	{
		int ok = 0, diff = 0, missT = 0, missR = 0, noDisk = 0, noName = 0;
		using S = DependencyCmakeCheckResult::Status;
		for (const auto& r : m_results)
		{
			switch (r.status)
			{
			case S::Ok: ++ok; break;
			case S::Different: ++diff; break;
			case S::MissingInTemplate: ++missT; break;
			case S::MissingInRepo: ++missR; break;
			case S::RepoNotOnDisk: ++noDisk; break;
			case S::LibraryNameUnreadable: ++noName; break;
			}
		}
		m_summaryLabel->setText(
			QString("%1 total: %2 OK, %3 different, %4 missing in template branch, "
				"%5 missing in repo, %6 repo folder not found, %7 LIBRARY_NAME unreadable")
			.arg(m_results.size()).arg(ok).arg(diff).arg(missT).arg(missR).arg(noDisk).arg(noName));
	}

	void DependencyCheckDialog::rebuildTree()
	{
		m_tree->clear();

		QVector<int> order(m_results.size());
		for (int i = 0; i < m_results.size(); ++i) order[i] = i;
		std::sort(order.begin(), order.end(), [&](int a, int b) {
			int oa = statusOrder(m_results[a].status);
			int ob = statusOrder(m_results[b].status);
			if (oa != ob) return oa < ob;
			return m_results[a].repoName.compare(m_results[b].repoName, Qt::CaseInsensitive) < 0;
			});

		using S = DependencyCmakeCheckResult::Status;
		QMap<int, QTreeWidgetItem*> groupItems;
		for (int idx : order)
		{
			const auto& r = m_results[idx];
			const int ord = statusOrder(r.status);
			QTreeWidgetItem* group = groupItems.value(ord, nullptr);
			if (!group)
			{
				group = new QTreeWidgetItem(m_tree);
				group->setText(0, DependencyCmakeChecker::statusText(r.status));
				QFont f = group->font(0);
				f.setBold(true);
				group->setFont(0, f);
				group->setForeground(0, QBrush(colorForStatus(r.status)));
				group->setFirstColumnSpanned(true);
				groupItems.insert(ord, group);
				group->setExpanded(true);
			}

			auto* it = new QTreeWidgetItem(group);
			it->setData(0, Qt::UserRole, idx);
			it->setText(0, r.repoName);
			it->setText(1, r.libraryName);
			it->setText(2, DependencyCmakeChecker::statusText(r.status));
			it->setForeground(2, QBrush(colorForStatus(r.status)));
			QString details;
			switch (r.status)
			{
			case S::Ok: details = r.repoCmakePath; break;
			case S::Different: details = "Repo <> Template — click to compare"; break;
			case S::MissingInTemplate: details = "No " + r.libraryName + ".cmake in template dep branch"; break;
			case S::MissingInRepo: details = "No " + r.libraryName + ".cmake in repo root"; break;
			case S::RepoNotOnDisk: details = r.repoPath; break;
			case S::LibraryNameUnreadable: details = r.repoPath + "/CMakeLists.txt"; break;
			}
			it->setText(3, details);

			if (r.status == S::Different || r.status == S::MissingInRepo || r.status == S::MissingInTemplate)
			{
				QFont f = it->font(0);
				f.setBold(true);
				it->setFont(0, f);
			}
		}
		for (int c = 0; c < m_tree->columnCount(); ++c)
			m_tree->resizeColumnToContents(c);
	}

	void DependencyCheckDialog::clearDiffPanes()
	{
		m_leftPane->clear();
		m_rightPane->clear();
		m_leftLabel->setText("Repo:");
		m_rightLabel->setText("Template:");
		m_copyButton->setEnabled(false);
	}

	void DependencyCheckDialog::onSelectionChanged()
	{
		auto items = m_tree->selectedItems();
		if (items.isEmpty())
		{
			clearDiffPanes();
			return;
		}
		QTreeWidgetItem* it = items.first();
		QVariant v = it->data(0, Qt::UserRole);
		if (!v.isValid())
		{
			clearDiffPanes();
			return;
		}
		int idx = v.toInt();
		if (idx < 0 || idx >= m_results.size())
		{
			clearDiffPanes();
			return;
		}
		showDiffFor(m_results[idx]);
	}

	void DependencyCheckDialog::showDiffFor(const DependencyCmakeCheckResult& r)
	{
		using S = DependencyCmakeCheckResult::Status;
		m_leftLabel->setText("Repo: " + r.repoCmakePath);
		m_rightLabel->setText("Template: " + r.templateCmakePath);
		m_leftPane->clear();
		m_rightPane->clear();

		if (r.status == S::Different)
		{
			applyDiffHighlight(r.repoContents, r.templateContents);
			m_copyButton->setEnabled(true);
		}
		else if (r.status == S::MissingInTemplate)
		{
			m_leftPane->setPlainText(r.repoContents);
			m_rightPane->setPlainText("(no file in template dependency branch — add it there manually)");
			m_copyButton->setEnabled(false);
		}
		else if (r.status == S::MissingInRepo)
		{
			m_leftPane->setPlainText("(no file in repo root — will be created by copy)");
			m_rightPane->setPlainText(r.templateContents);
			m_copyButton->setEnabled(!r.templateCmakePath.isEmpty() && !r.repoCmakePath.isEmpty());
		}
		else
		{
			m_copyButton->setEnabled(false);
		}
	}

	void DependencyCheckDialog::applyDiffHighlight(const QString& leftText, const QString& rightText)
	{
		QString ln = leftText; ln.replace("\r\n", "\n"); ln.replace('\r', '\n');
		QString rn = rightText; rn.replace("\r\n", "\n"); rn.replace('\r', '\n');
		const QStringList a = ln.split('\n');
		const QStringList b = rn.split('\n');

		m_leftPane->setPlainText(a.join('\n'));
		m_rightPane->setPlainText(b.join('\n'));

		QVector<bool> aSame, bSame;
		computeLcsDiff(a, b, aSame, bSame);

		auto highlightPane = [](QPlainTextEdit* pane, const QVector<bool>& same, const QColor& color) {
			QList<QTextEdit::ExtraSelection> sels;
			QTextDocument* doc = pane->document();
			for (int i = 0; i < same.size(); ++i)
			{
				if (same[i]) continue;
				QTextBlock blk = doc->findBlockByNumber(i);
				if (!blk.isValid()) continue;
				QTextEdit::ExtraSelection sel;
				sel.format.setBackground(color);
				sel.format.setProperty(QTextFormat::FullWidthSelection, true);
				sel.cursor = QTextCursor(blk);
				sel.cursor.clearSelection();
				sels.append(sel);
			}
			pane->setExtraSelections(sels);
		};
		highlightPane(m_leftPane, aSame, QColor(255, 200, 200));
		highlightPane(m_rightPane, bSame, QColor(200, 255, 200));
	}

	void DependencyCheckDialog::onCopyTemplateToRepoClicked()
	{
		auto items = m_tree->selectedItems();
		if (items.isEmpty()) return;
		QTreeWidgetItem* it = items.first();
		QVariant v = it->data(0, Qt::UserRole);
		if (!v.isValid()) return;
		int idx = v.toInt();
		if (idx < 0 || idx >= m_results.size()) return;
		const auto& r = m_results[idx];

		auto btn = QMessageBox::question(this, "Overwrite repo file?",
			QString("Overwrite\n\n  %1\n\nwith the template copy\n\n  %2\n\nContinue?")
			.arg(r.repoCmakePath, r.templateCmakePath),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
		if (btn != QMessageBox::Yes) return;

		QString err;
		if (!DependencyCmakeChecker::copyTemplateToRepo(r, &err))
		{
			QMessageBox::critical(this, "Copy failed", err.isEmpty() ? "Unknown error." : err);
			return;
		}

		DependencyCmakeCheckResult updated = DependencyCmakeChecker::runCheckFor(r.repoPath);
		m_results[idx] = updated;
		const int treeIdx = idx;
		rebuildTree();
		updateSummaryLabel();

		// Re-select the same repo (if still present).
		for (int gi = 0; gi < m_tree->topLevelItemCount(); ++gi)
		{
			QTreeWidgetItem* g = m_tree->topLevelItem(gi);
			for (int ci = 0; ci < g->childCount(); ++ci)
			{
				QTreeWidgetItem* c = g->child(ci);
				if (c->data(0, Qt::UserRole).toInt() == treeIdx)
				{
					m_tree->setCurrentItem(c);
					return;
				}
			}
		}
		clearDiffPanes();
	}

	void DependencyCheckDialog::onRefreshClicked()
	{
		emit refreshRequested();
	}
}
