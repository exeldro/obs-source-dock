#pragma once

#include <qboxlayout.h>
#include <QCheckBox>
#include <QDockWidget>
#include <QSlider>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <memory>
#include <set>
#include <vector>

#include "obs.h"
#include <obs-frontend-api.h>
#include <QSplitter>

#include "media-control.hpp"
#include "obs.hpp"
#include "qt-display.hpp"
#include "volume-meter.hpp"

class OBSPropertiesView;
class FilterCollapsibleSection;
class AlignmentSelector;
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QPushButton;
class QTimer;

#define SHOW_PREVIEW 1
#define SHOW_AUDIO 2
#define SHOW_VOLUME 4
#define SHOW_MUTE 8
#define SHOW_MEDIA 16
#define SHOW_ALL 31

typedef std::function<bool(QObject *, QEvent *)> EventFilterFunc;

class OBSEventFilter : public QObject {
	Q_OBJECT
public:
	OBSEventFilter(EventFilterFunc filter_) : filter(filter_) {}

protected:
	bool eventFilter(QObject *obj, QEvent *event) { return filter(obj, event); }

public:
	EventFilterFunc filter;
};

class LockedCheckBox : public QCheckBox {
	Q_OBJECT

public:
	LockedCheckBox();
	explicit LockedCheckBox(QWidget *parent);
};

class VisibilityCheckBox : public QCheckBox {
	Q_OBJECT

public:
	VisibilityCheckBox();
	explicit VisibilityCheckBox(QWidget *parent);
};

class MuteCheckBox : public QCheckBox {
	Q_OBJECT
public:
	MuteCheckBox();
	explicit MuteCheckBox(QWidget *parent);
};

class SliderIgnoreScroll : public QSlider {
	Q_OBJECT

public:
	SliderIgnoreScroll(QWidget *parent = nullptr);
	SliderIgnoreScroll(Qt::Orientation orientation, QWidget *parent = nullptr);

protected:
	virtual void wheelEvent(QWheelEvent *event) override;
};

class SourceDock : public QSplitter {
	Q_OBJECT

private:
	OBSSource source = nullptr;
	std::unique_ptr<OBSEventFilter> eventFilter;
	QAction *action = nullptr;
	float zoom = 1.0f;
	float scrollX = 0.5f;
	float scrollY = 0.5f;
	int scrollingFromX = 0;
	int scrollingFromY = 0;
	bool selected;

	OBSQTDisplay *preview = nullptr;
	VolumeMeter *volMeter = nullptr;
	QWidget *volMeterWidget = nullptr;
	obs_volmeter_t *obs_volmeter = nullptr;
	LockedCheckBox *locked = nullptr;
	SliderIgnoreScroll *slider = nullptr;
	MuteCheckBox *mute = nullptr;
	MediaControl *mediaControl = nullptr;
	bool showTimeDecimals = true;
	bool showTimeRemaining = true;
	QWidget *volControl = nullptr;
	bool switch_scene_enabled = false;
	bool propertiesEnabled_ = false;
	bool filtersEnabled_ = false;
	bool transformEnabled_ = false;
	QWidget *transformWidget_ = nullptr;
	QDoubleSpinBox *xformPosX_ = nullptr, *xformPosY_ = nullptr;
	QDoubleSpinBox *xformSizeX_ = nullptr, *xformSizeY_ = nullptr;
	QDoubleSpinBox *xformRot_ = nullptr;
	AlignmentSelector *xformAlign_ = nullptr;
	QComboBox *xformBoundsType_ = nullptr;
	AlignmentSelector *xformBoundsAlign_ = nullptr;
	QDoubleSpinBox *xformBoundsX_ = nullptr, *xformBoundsY_ = nullptr;
	QCheckBox *xformCropToBounds_ = nullptr;
	QSpinBox *xformCropL_ = nullptr, *xformCropR_ = nullptr;
	QSpinBox *xformCropT_ = nullptr, *xformCropB_ = nullptr;
	obs_sceneitem_t *xformItem_ = nullptr;
	bool xformIgnoreChange_ = false;
	QTimer *xformTimer_ = nullptr;
	OBSSignal xformSignal_;
	OBSSignal xformRemovedSignal_;
	obs_transform_info copiedXformInfo;
	obs_sceneitem_crop copiedCropInfo;
	bool hasCopiedXform = false;
	QFrame *activeFrame = nullptr;
	QLabel *activeLabel = nullptr;
	QWidget *sceneItems = nullptr;
	QScrollArea *sceneItemsScrollArea = nullptr;
	OBSPropertiesView *propertiesView = nullptr;
	QWidget *filtersPanel = nullptr;
	QScrollArea *filtersScroll = nullptr;
	QWidget *filtersContainer = nullptr;
	QVBoxLayout *filtersLayout = nullptr;
	QPushButton *addFilterButton = nullptr;
	QPushButton *removeFilterButton = nullptr;
	QPushButton *moveFilterUpButton = nullptr;
	QPushButton *moveFilterDownButton = nullptr;
	OBSSource selectedFilter;
	std::set<obs_source_t *> collapsedFilters;

	struct FilterEntry {
		OBSSource filter;
		FilterCollapsibleSection *section = nullptr;
		OBSPropertiesView *view = nullptr;
		OBSSignal renameSig;
		OBSSignal updateSig;
		OBSSignal enableSig;
	};
	std::vector<FilterEntry> filterEntries;
	OBSSignal filterAddSig;
	OBSSignal filterRemoveSig;
	OBSSignal reorderFiltersSig;
	QPlainTextEdit *textInput = nullptr;
	QTimer *textInputTimer = nullptr;
	obs_data_t *textInputCustomStyle = nullptr;

	OBSSignal visibleSignal;
	OBSSignal addSignal;
	OBSSignal removeSignal;
	OBSSignal reorderSignal;
	OBSSignal refreshSignal;

	static void DrawPreview(void *data, uint32_t cx, uint32_t cy);

	static void OBSVolumeLevel(void *data, const float magnitude[MAX_AUDIO_CHANNELS], const float peak[MAX_AUDIO_CHANNELS],
				   const float inputPeak[MAX_AUDIO_CHANNELS]);
	static void OBSVolume(void *data, calldata_t *calldata);
	static void OBSMute(void *data, calldata_t *calldata);
	static void OBSActiveChanged(void *, calldata_t *);
	static void OnFilterListChanged(void *data, calldata_t *params);
	static bool AddSceneItem(obs_scene_t *scene, obs_sceneitem_t *item, void *data);
	static bool GetSceneItemCount(obs_scene_t *scene, obs_sceneitem_t *item, void *data);
	static void OnXformItemTransform(void *data, calldata_t *params);
	static void OnXformItemRemove(void *data, calldata_t *params);

	void RebuildFilterSections();
	void ClearFilterSections();
	void CreateFiltersWidget();
	void ShowAddFilterMenu();
	void SelectFilter(obs_source_t *filter);
	void MoveSelectedFilter(bool up);
	void UpdateFilterToolbar();
	bool GetSourceRelativeXY(int mouseX, int mouseY, int &x, int &y);

	bool HandleMouseClickEvent(QMouseEvent *event);
	bool HandleMouseMoveEvent(QMouseEvent *event);
	bool HandleMouseWheelEvent(QWheelEvent *event);
	bool HandleFocusEvent(QFocusEvent *event);
	bool HandleKeyEvent(QKeyEvent *event);

	obs_sceneitem_t *FindXformItem();
	void LoadXformFromItem();
	void ApplyXformFromUI();
	void ApplyCropFromUI();
	void XformBoundsTypeChanged(int index);
	void XformAlignChanged(int index);
	void SetXformSignalsBlocked(bool blocked);
	void ConnectXformSignals(obs_sceneitem_t *item);
	void DisconnectXformSignals();
	void CheckXformItem();

	OBSEventFilter *BuildEventFilter();

private slots:
	void LockVolumeControl(bool lock);
	void MuteVolumeControl(bool mute);
	void SliderChanged(int vol);
	void SetOutputVolume(double volume);
	void SetMute(bool muted);
	void ActiveChanged();
	void VisibilityChanged(int id);
	void RefreshItems();
	void SetActive(int active);

public:
	SourceDock(QString name, bool selected, QWidget *parent = nullptr);
	~SourceDock();

	void SetSource(const OBSSource source_);
	OBSSource GetSource();

	bool GetSelected() { return selected; }

	void setAction(QAction *action);

	void EnablePreview();
	void DisablePreview();
	bool PreviewEnabled();

	void EnableVolMeter();
	void DisableVolMeter();
	bool VolMeterEnabled();

	void EnableVolControls();
	void UpdateVolControls();
	void DisableVolControls();
	bool VolControlsEnabled();

	void EnableMediaControls();
	void DisableMediaControls();
	bool MediaControlsEnabled();
	bool GetShowMs() { return mediaControl ? mediaControl->GetShowMs() : showTimeDecimals; }
	void SetShowMs(bool b) { showTimeDecimals = b; }
	bool GetShowTimeRemaining() { return mediaControl ? mediaControl->GetShowTimeRemaining() : showTimeRemaining; }
	void SetShowTimeRemaining(bool b) { showTimeRemaining = b; }

	void EnableSwitchScene();
	void DisableSwitchScene();
	bool SwitchSceneEnabled();

	void EnableShowActive();
	void DisableShowActive();
	bool ShowActiveEnabled();

	void EnableSceneItems();
	void DisableSceneItems();
	bool SceneItemsEnabled();

	void EnableProperties();
	void DisableProperties();
	bool PropertiesEnabled();

	void EnableFilters();
	void DisableFilters();
	bool FiltersEnabled();

	void EnableTransform();
	void DisableTransform();
	bool TransformEnabled();

	void EnableTextInput();
	void DisableTextInput();
	bool TextInputEnabled();

	obs_data_t *GetCustomTextInputStyle();
	void SetCustomTextInputStyle(obs_data_t *);
	void ApplyCustomTextInputStyle();

	float GetZoom() const { return zoom; }
	void SetZoom(float zoom);
	float GetScrollX() { return scrollX; }
	void SetScrollX(float scroll);
	float GetScrollY() { return scrollY; }
	void SetScrollY(float scroll);

	QByteArray saveSplitState();
	bool restoreSplitState(const QByteArray &splitState);
};

inline std::list<SourceDock *> source_docks;
inline std::list<QMainWindow *> source_windows;
