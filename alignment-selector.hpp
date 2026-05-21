/* Derived from OBS frontend/components/AlignmentSelector.hpp (GPL-2.0-or-later).
 * Accessibility hooks removed for plugin use. */

#pragma once

#include <QFocusEvent>
#include <QKeyEvent>
#include <QWidget>

class AlignmentSelector : public QWidget {
	Q_OBJECT

public:
	explicit AlignmentSelector(QWidget *parent = nullptr);

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;
	Qt::Alignment value() const;
	int currentIndex() const;

	void setAlignment(Qt::Alignment alignment);
	void setCurrentIndex(int index);

signals:
	void valueChanged(Qt::Alignment value);
	void currentIndexChanged(int value);

protected:
	QRect cellRect(int index) const;

	void paintEvent(QPaintEvent *event) override;
	void leaveEvent(QEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void focusInEvent(QFocusEvent *event) override;
	void focusOutEvent(QFocusEvent *event) override;

private:
	Qt::Alignment alignment = Qt::AlignTop | Qt::AlignLeft;

	int hoveredCell = -1;
	int focusedCell = 4;
	int selectedCell = 4;

	QRect gridRect() const;

	void moveFocusedCell(int moveX, int moveY);
	void setFocusedCell(int cell);
	void selectCell(int cell);
	Qt::Alignment cellAlignment(int index) const;
};
