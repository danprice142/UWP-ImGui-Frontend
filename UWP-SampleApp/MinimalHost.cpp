#include "MinimalHost.h"

#include <imgui.h>

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <utility>

namespace UwpImGuiFrontend::Sample
{
MinimalHost::MinimalHost()
{
	m_inputMappingHost.SetDsuServerEnumerator([this] {
		return m_companionModel.servers;
	});
	const MappingSaveResult profiles = m_inputMappingHost.SetProfileStorePath(
		StateRoot() / "controller-profiles.json");
	if (!profiles.succeeded)
		m_notifications.Push("Controller profiles: " + profiles.error);
}

MinimalHost::~MinimalHost()
{
	if (m_contextArtwork)
		ReleaseTexture(m_contextArtwork);
	if (m_picker)
		m_picker->CancelCallbacks();
}

bool MinimalHost::DirectionRepeat::Update(bool held, float deltaSeconds) noexcept
{
	if (!held)
	{
		Reset();
		return false;
	}
	if (!wasHeld)
	{
		wasHeld = true;
		return true;
	}
	elapsed += std::clamp(deltaSeconds, 0.0f, 0.1f);
	if (elapsed < nextRepeat)
		return false;
	elapsed = 0.0f;
	nextRepeat = 0.08f;
	return true;
}

void MinimalHost::DirectionRepeat::Reset() noexcept
{
	wasHeld = false;
	elapsed = 0.0f;
	nextRepeat = 0.30f;
}

std::vector<LibraryItem> MinimalHost::SnapshotCatalogue()
{
	return m_catalogue;
}

RunningContent MinimalHost::GetRunningContent() const
{
	return m_runningContent;
}

DsuEndpoint MinimalHost::GetDsuEndpoint() const
{
	return m_endpoint;
}

bool MinimalHost::StartStream(const StreamRequest&)
{
	m_streamFailure = "The sample host has no encoder adapter";
	return false;
}

void MinimalHost::StopStream(bool)
{
}

std::optional<ActiveStream> MinimalHost::GetActiveStream() const
{
	return std::nullopt;
}

std::optional<std::string> MinimalHost::TakeStreamFailure()
{
	return std::exchange(m_streamFailure, std::nullopt);
}

void MinimalHost::Log(LogLevel, std::string_view)
{
}

std::filesystem::path MinimalHost::ResourceRoot() const
{
	return std::filesystem::path(
		winrt::Windows::ApplicationModel::Package::Current().InstalledLocation().Path().c_str()) /
		"resources";
}

std::filesystem::path MinimalHost::StateRoot() const
{
	return std::filesystem::path(
		winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path().c_str());
}

TextureHandle MinimalHost::LoadTexture(const std::filesystem::path& path)
{
	return m_loadTexture ? m_loadTexture(path) : TextureHandle{};
}

void MinimalHost::ReleaseTexture(TextureHandle texture)
{
	if (m_releaseTexture)
		m_releaseTexture(texture);
}

bool MinimalHost::RequestLaunch(ItemId item)
{
	const auto found = std::find_if(m_catalogue.begin(), m_catalogue.end(),
		[item](const LibraryItem& entry) { return entry.id == item; });
	if (found == m_catalogue.end())
		return false;
	if (const MappingSaveResult routes =
		m_inputMappingHost.ActivateProfileRoutes(found->id); !routes.succeeded)
	{
		m_notifications.Push("Controller routes: " + routes.error);
		return false;
	}

	m_runningContent = { found->id, found->name, true };
	return true;
}

void MinimalHost::OpenContextMenu(ItemId item)
{
	if (m_contextArtwork)
	{
		ReleaseTexture(m_contextArtwork);
		m_contextArtwork = {};
	}
	m_contextItem = item;
	m_titleOptionsState = {};
	const auto found = std::ranges::find_if(m_catalogue,
		[item](const LibraryItem& entry) { return entry.id == item; });
	if (found != m_catalogue.end())
	{
		const MediaAsset* artwork = FindMedia(*found, MediaKind::Cover2D);
		if (!artwork)
			artwork = FindMedia(*found, MediaKind::Cover3D);
		if (artwork)
			m_contextArtwork = LoadTexture(artwork->path);
	}
}

void MinimalHost::Execute(HostCommand command)
{
	switch (command)
	{
	case HostCommand::AddContent:
		m_activePage = "library";
		m_libraryView.OpenAddGamesFolder();
		break;
	case HostCommand::OpenHome:
		m_activePage.clear();
		m_inputMapper.Close();
		m_mapperScope = MapperScope::None;
		CloseContextMenu();
		break;
	case HostCommand::OpenSettings:
		m_activePage = "settings";
		break;
	case HostCommand::OpenControllers:
		m_activePage = "controllers";
		OpenInputMapper(std::nullopt);
		break;
	case HostCommand::OpenGraphics:
		m_activePage = "graphics";
		break;
	case HostCommand::OpenTitleManager:
		m_activePage = "library";
		break;
	case HostCommand::CycleTheme:
		m_interfaceSettings.themeIndex = (m_interfaceSettings.themeIndex + 1) %
			static_cast<int>(ShellThemes().size());
		m_notifications.Push(std::string("Theme: ") +
			ShellThemes()[m_interfaceSettings.themeIndex].name);
		break;
	case HostCommand::ExitApplication:
		winrt::Windows::ApplicationModel::Core::CoreApplication::Exit();
		break;
	case HostCommand::StopContent:
		m_runningContent = {};
		if (const MappingSaveResult routes =
			m_inputMappingHost.ActivateProfileRoutes(std::nullopt); !routes.succeeded)
		{
			m_notifications.Push("Controller routes: " + routes.error);
		}
		break;
	default:
		break;
	}
}

void MinimalHost::DrawSettingsPage(std::string_view pageId)
{
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	if (!viewport)
		return;
	const ShellLayoutContext context = MakeShellLayout(viewport->WorkSize,
		viewport->WorkPos);
	const float panelInset = 32.0f;
	UnitRect panel{ panelInset, panelInset,
		context.layoutUnitsW - panelInset * 2.0f,
		context.layoutUnitsH - panelInset * 2.0f };
	if (pageId == "context")
	{
		const bool metadataSearch = m_metadataEditor && m_metadataEditor->IsOpen() &&
			m_metadataEditor->View() == MetadataEditorView::MatchBrowser;
		const bool metadataOpen = m_metadataEditor && m_metadataEditor->IsOpen();
		if (metadataOpen)
		{
			const float requestedWidth = metadataSearch ?
				context.layoutUnitsW - 36.0f : 1080.0f;
			const float width = std::min(requestedWidth,
				std::max(420.0f, context.layoutUnitsW -
					(metadataSearch ? 36.0f : 80.0f)));
			const float requestedHeight = metadataSearch ?
				context.layoutUnitsH - 32.0f : 650.0f;
			const float height = std::min(requestedHeight,
				std::max(360.0f, context.layoutUnitsH -
					(metadataSearch ? 32.0f : 48.0f)));
			panel = CenteredPanel(context, width, height);
		}
	}
	ImGui::SetNextWindowPos(viewport->WorkPos);
	ImGui::SetNextWindowSize(viewport->WorkSize);
	constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
		ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoBackground;
	if (!ImGui::Begin("Reusable frontend gallery", nullptr, flags))
	{
		ImGui::End();
		return;
	}
	ImDrawList* draw = ImGui::GetWindowDrawList();
	if ((pageId == "controllers" && m_mapperScope == MapperScope::Global) ||
		(pageId == "context" && m_mapperScope == MapperScope::Title))
	{
		DrawInputMapper(context, draw);
		const auto notifications = m_notifications.Snapshot();
		DrawNotificationCards(draw, context, CurrentWidgetTheme(), notifications);
		ImGui::End();
		return;
	}
	DrawDimmedBackground();
	if (pageId == "context")
	{
		if (m_metadataEditor && m_metadataEditor->IsOpen())
			DrawOverlayPanel(draw, context, panel, CurrentWidgetTheme());
		DrawContextMenu(context, draw, panel);
		const auto notifications = m_notifications.Snapshot();
		DrawNotificationCards(draw, context, CurrentWidgetTheme(), notifications);
		ImGui::End();
		return;
	}
	DrawOverlayPanel(draw, context, panel, CurrentWidgetTheme(), 0.96f);
	const UnitRect content = panel.Shrunk(30.0f);
	ImGui::SetCursorScreenPos(RectMinPx(context, content));
	ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);
	ImGui::BeginChild("sample-overlay-content", ToPx(context, content.w, content.h),
		false, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NavFlattened |
			ImGuiWindowFlags_NoBackground);
	if (pageId == "settings")
	{
		const auto storagePresets = MakeXboxStorageLocationPresets(
			L"D:\\DevelopmentFiles\\SampleFrontend", L"E:\\SampleFrontend");
		SettingsViewModel model;
		model.interfaceSettings = m_interfaceSettings;
		model.screenScraper = m_screenScraperModel;
		model.companion = m_companionModel;
		if (!model.communityLinkGroups.empty())
			model.communityLinkGroups.front().selected = m_communitySelection;
		StorageSettingsEntry storage;
		storage.model.id = "sample-storage";
		storage.model.label = "Application storage";
		storage.model.currentPath = m_storagePath;
		storage.model.presets = storagePresets;
		storage.model.customPicker.futureAccessToken = L"sample-storage-folder";
		storage.callbacks.selected = [this](StorageLocationSelection selection) {
			m_storagePath = std::move(selection.path);
			m_notifications.Push("Storage location updated");
		};
		storage.callbacks.failed = [this](std::string_view message) {
			m_notifications.Push(std::string(message));
		};
		model.storage.push_back(std::move(storage));
		if (!m_pendingSettingsPage.empty())
		{
			m_settingsView.SelectPage(m_pendingSettingsPage, model);
			m_pendingSettingsPage.clear();
		}
		m_settingsView.Draw(model, {
			.screenScraper = m_screenScraperService,
			.credentials = m_credentials.get(),
			.picker = m_picker.get(),
		}, {
			.persistInterface = [this](const InterfaceSettingsModel& value) {
				m_interfaceSettings = value;
				if (m_frontend)
					m_frontend->SetAnimateLaunches(value.animateLaunches);
			},
			.screenScraper = {
				.makeRequest = [this](ScreenScraperCredentials account,
					ScreenScraperOptions options) {
					ScreenScraperRequest request;
					request.account = std::move(account);
					request.options = options;
					request.platformSystemId = 1;
					request.platformMediaDirectory = StateRoot() / "media";
					request.progressFile = StateRoot() / "scrape-progress.json";
					for (const LibraryItem& item : m_catalogue)
					{
						request.targets.push_back({
							.id = item.id,
							.systemId = request.platformSystemId,
							.name = item.name,
							.region = item.region,
							.contentPath = item.launchPath,
							.mediaDirectory = request.platformMediaDirectory /
								std::to_string(item.id),
							.esDeMedia = MakeEsDeMediaLayout(
								m_screenScraperModel.mediaDirectory,
								"sample", item.launchPath),
						});
					}
					return request;
				},
				.persist = [this](const ScreenScraperPanelModel& value) {
					m_screenScraperModel = value;
				},
				.notify = [this](std::string_view message) {
					m_notifications.Push(std::string(message));
				},
				.mediaDirectorySelected = [this](StorageLocationSelection selection) {
					m_screenScraperModel.mediaDirectory = std::move(selection.path);
					m_notifications.Push("ScreenScraper media location updated");
				},
			},
				.persistCompanion = [this](const CompanionPanelModel& value) {
					m_companionModel = value;
					m_endpoint = MakeCompanionEndpoint(value);
			},
			.openUri = [this](std::string_view uri) { OpenUri(uri); },
			.notify = [this](std::string_view message) {
				m_notifications.Push(std::string(message));
			},
		}, {}, ImGui::GetContentRegionAvail());
		m_interfaceSettings = model.interfaceSettings;
		m_screenScraperModel = model.screenScraper;
		m_companionModel = model.companion;
		if (!model.communityLinkGroups.empty())
			m_communitySelection = model.communityLinkGroups.front().selected;
	}
	else if (pageId == "library")
	{
		const auto gameFolderPresets = MakeXboxStorageLocationPresets(
			L"D:\\DevelopmentFiles\\Games", L"E:\\Games");
		StorageLocationSelectorModel gamesFolderSelector;
		gamesFolderSelector.id = "sample-game-library";
		gamesFolderSelector.label = "Games directory";
		gamesFolderSelector.currentPath = m_gamesPath;
		gamesFolderSelector.presets = gameFolderPresets;
		gamesFolderSelector.promptLabel = "Select storage location";
		gamesFolderSelector.currentPathLabel = "Folder";
		gamesFolderSelector.customPicker.futureAccessToken =
			L"sample-game-library-folder";
		(void)m_libraryView.Draw({
			.items = m_catalogue,
			.contextRequested = std::exchange(m_libraryContextRequested, false),
			.emptyLabel = "No library items found.",
			.gamesFolderSelector = gamesFolderSelector,
			.picker = m_picker.get(),
		}, {
			.launch = [this](const LibraryItem& item) {
				(void)RequestLaunch(item.id);
			},
			.openContextMenu = [this](const LibraryItem& item) {
				OpenContextMenu(item.id);
			},
			.selectionChanged = [this](const LibraryItem& item) {
				m_notifications.Push("Selected " + item.name);
			},
			.addContent = [this] {
				m_notifications.Push("Storage location selection is unavailable");
			},
			.refresh = [this] {
				m_notifications.Push("Library refreshed");
			},
			.addGamesFolder = {
				.selected = [this](StorageLocationSelection selection) {
					m_gamesPath = std::move(selection.path);
					m_notifications.Push("Games directory updated");
				},
				.failed = [this](std::string_view message) {
					m_notifications.Push(std::string(message));
				},
			},
		}, ImGui::GetContentRegionAvail());
	}
	else if (pageId == "graphics")
	{
		DrawGraphicsPage();
	}
	else
	{
		DrawComponentGallery(context, draw);
	}
	ImGui::EndChild();
	ImGui::PopStyleVar(2);
	if (ConsumeWidgetBackPressed())
		m_activePage.clear();
	const auto notifications = m_notifications.Snapshot();
	DrawNotificationCards(draw, context, CurrentWidgetTheme(), notifications);
	ImGui::End();
}

void MinimalHost::DrawGraphicsPage()
{
	const GraphicsViewModel model;
	const GraphicsViewResult result = m_graphicsView.Draw(model,
		ImGui::GetContentRegionAvail());
	if (result.closeRequested)
		m_activePage.clear();
}

void MinimalHost::OpenUri(std::string_view uri)
{
	if (uri.empty())
		return;
	try
	{
		(void)winrt::Windows::System::Launcher::LaunchUriAsync(
			winrt::Windows::Foundation::Uri(winrt::to_hstring(uri)));
	}
	catch (const winrt::hresult_error& error)
	{
		m_notifications.Push("Unable to open URI: " +
			winrt::to_string(error.message()));
	}
}

void MinimalHost::PersistFrontendState(std::string_view data)
{
	std::ofstream output(StateRoot() / "frontend-state.txt", std::ios::binary | std::ios::trunc);
	output.write(data.data(), static_cast<std::streamsize>(data.size()));
}

std::string MinimalHost::LoadFrontendState() const
{
	std::ifstream input(StateRoot() / "frontend-state.txt", std::ios::binary);
	return { std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>() };
}

void MinimalHost::SetCatalogue(std::vector<LibraryItem> catalogue)
{
	m_catalogue = std::move(catalogue);
}

void MinimalHost::SetDsuEndpoint(DsuEndpoint endpoint)
{
	m_endpoint = std::move(endpoint);
	m_companionModel.servers = {{
		.id = "default",
		.name = "DSU Server",
		.host = m_endpoint.host,
		.port = m_endpoint.port,
		.enabled = m_endpoint.enabled,
	}};
	m_companionModel.streamingEnabled = m_endpoint.streamingEnabled;
	m_companionModel.streamingUrl = m_endpoint.streamingUrl;
}

void MinimalHost::AttachScreenScraper(IScreenScraperService& service)
{
	m_screenScraperService = &service;
	m_screenScraperModel.progressFile = StateRoot() / "scrape-progress.json";
	m_screenScraperModel.mediaDirectory = L"E:\\ES-DE\\downloaded_media";
	const auto mediaPresets = MakeXboxStorageLocationPresets(
		L"D:\\DevelopmentFiles\\ES-DE\\downloaded_media",
		L"E:\\ES-DE\\downloaded_media");
	m_screenScraperModel.mediaDirectoryPresets.assign(
		mediaPresets.begin(), mediaPresets.end());
	m_screenScraperModel.mediaDirectoryPicker.futureAccessToken =
		L"sample-screenscraper-media";
	m_metadataEditor = std::make_unique<MetadataEditor>(service);
	if (!m_credentials)
		m_credentials = CreatePasswordVaultCredentialStore(
			L"UwpImGuiFrontend.Sample.ScreenScraper");
	if (!m_picker)
		m_picker = CreatePickerService();
}

void MinimalHost::SetTextureCallbacks(
	std::function<TextureHandle(const std::filesystem::path&)> load,
	std::function<void(TextureHandle)> release)
{
	m_inputMappingHost.SetControllerPreviewCallbacks(
		ResourceRoot() / "controller-previews", load, release);
	m_loadTexture = std::move(load);
	m_releaseTexture = std::move(release);
}

void MinimalHost::SetInputCallbacks(
	SampleInputMappingHost::DeviceEnumerator enumerate,
	SampleInputMappingHost::LiveInputReader read)
{
	m_inputMappingHost.SetInputCallbacks(std::move(enumerate), std::move(read));
}

bool MinimalHost::HandleOverlayInput(const FrameInput& input,
	const FrameInput& previousInput)
{
	if (!OwnsOverlayInput())
		return false;
	m_contextDetailScroll = m_contextItem &&
		(!m_metadataEditor || !m_metadataEditor->IsOpen()) ?
		-input.rightStickY * 520.0f * input.deltaSeconds : 0.0f;

	if (m_mapperScope != MapperScope::None)
	{
		const bool up = input.up || input.leftStickY >= 0.55f;
		const bool down = input.down || input.leftStickY <= -0.55f;
		const bool left = input.left || input.leftStickX <= -0.55f;
		const bool right = input.right || input.leftStickX >= 0.55f;
		m_mapperFrameInput = {
			.deltaSeconds = input.deltaSeconds,
			.up = m_mapperRepeat[0].Update(up, input.deltaSeconds),
			.down = m_mapperRepeat[1].Update(down, input.deltaSeconds),
			.left = m_mapperRepeat[2].Update(left, input.deltaSeconds),
			.right = m_mapperRepeat[3].Update(right, input.deltaSeconds),
			.accept = input.accept && !previousInput.accept,
			.back = input.back && !previousInput.back,
			.context = input.context && !previousInput.context,
			.alternate = input.alternate && !previousInput.alternate,
			.menu = input.menu && !previousInput.menu,
			.view = input.view && !previousInput.view,
			.leftShoulder = input.leftShoulder && !previousInput.leftShoulder,
			.rightShoulder = input.rightShoulder && !previousInput.rightShoulder,
			.controllerInputHeld = input.controllerInputHeld,
			.leftStickX = input.leftStickX,
			.leftStickY = input.leftStickY,
			.rightStickX = input.rightStickX,
			.rightStickY = input.rightStickY,
			.pointer = input.pointer,
			.pointerPressed = input.pointerPressed,
		};
		return true;
	}
	for (auto& repeat : m_mapperRepeat)
		repeat.Reset();

	if (m_contextItem && (!m_metadataEditor || !m_metadataEditor->IsOpen()) &&
		input.back && !previousInput.back)
	{
		// Consume B before it reaches shell navigation.
		(void)ConsumeWidgetBackPressed();
		CloseContextMenu();
		return true;
	}

	if (m_activePage == "library" && input.context && !previousInput.context)
	{
		m_libraryContextRequested = true;
		return true;
	}
	if (m_metadataEditor && m_metadataEditor->IsOpen())
	{
		const MetadataEditorEvent event = m_metadataEditor->HandleInput({
			.accept = input.accept && !previousInput.accept,
			.back = input.back && !previousInput.back,
			.up = input.up && !previousInput.up,
			.down = input.down && !previousInput.down,
			.left = input.left && !previousInput.left,
			.right = input.right && !previousInput.right,
			.leftShoulder = input.leftShoulder && !previousInput.leftShoulder,
			.rightShoulder = input.rightShoulder && !previousInput.rightShoulder,
			.rightStickY = input.rightStickY,
			.deltaSeconds = input.deltaSeconds,
		});
		if (event != MetadataEditorEvent::None)
		{
			// Consume the editor's B before drawing title options.
			(void)ConsumeWidgetBackPressed();
		}
	}
	return true;
}

void MinimalHost::DrawOverlayPages()
{
	if (m_activePage.empty() && !m_contextItem)
		return;
	DrawSettingsPage(m_contextItem ? "context" : m_activePage);
}

void MinimalHost::DrawComponentGallery(const ShellLayoutContext& context,
	ImDrawList* draw)
{
	const std::array tabs{
		SplitViewTab{ "controls", "Controls" },
		SplitViewTab{ "library", "Data table" },
		SplitViewTab{ "services", "Services" },
		SplitViewTab{ "dialogs", "Dialogs" },
	};
	DrawSplitView("sample-gallery", m_splitState, tabs,
		[this](std::size_t page) {
			switch (page)
			{
			case 0:
			{
				SectionTitle("Form controls");
				(void)NativeInputText("Display name", m_displayName.data(),
					m_displayName.size());
				(void)ShellCheckbox("Feature enabled", &m_featureEnabled);
				(void)ShellSliderFloat("Interface scale", &m_interfaceScale,
					0.75f, 1.5f, "%.2f");
				(void)ShellSliderInt("Cache limit", &m_cacheLimit, 64, 2048);
				(void)ShellIntegerStepper("Worker count", &m_workerCount, 1, 16);
				const std::array choices{
					ChoiceItem{ "balanced", "Balanced" },
					ChoiceItem{ "quality", "Quality" },
					ChoiceItem{ "performance", "Performance" },
				};
				(void)ShellCombo("Preset", &m_quality, choices);
				(void)ShellColorEdit("Accent color", &m_accent);
				ShellProgressBar(0.68f, "68%");
				break;
			}
			case 1:
			{
				const std::array columns{
					DataTableColumn{ "art", "", DataTableColumnKind::Artwork, 78.0f },
					DataTableColumn{ "name", "Name", DataTableColumnKind::PrimaryText,
						2.4f, true },
					DataTableColumn{ "platform", "Platform", DataTableColumnKind::Text,
						1.0f, true },
					DataTableColumn{ "action", "Action", DataTableColumnKind::Action,
						104.0f },
				};
				std::vector<DataTableRow> rows;
				rows.reserve(m_catalogue.size());
				for (const LibraryItem& item : m_catalogue)
				{
					rows.push_back({ item.id, {
						{ {}, {} },
						{ item.name },
						{ item.platform },
						{ "Open" },
					} });
				}
				if (rows.empty())
					ImGui::TextDisabled("The sample catalogue is empty.");
				else if (const auto result = DrawDataTable("sample-data-table",
					m_tableState, columns, rows); result.activatedRow)
				{
					m_notifications.Push("Selected " +
						m_catalogue[*result.activatedRow].name);
				}
				break;
			}
			case 2:
				if (m_screenScraperService && m_credentials)
				{
					m_screenScraperPanel.Draw(m_screenScraperModel,
						*m_screenScraperService, *m_credentials, {
							.makeRequest = [this](ScreenScraperCredentials account,
								ScreenScraperOptions options) {
								ScreenScraperRequest request;
								request.account = std::move(account);
								request.options = options;
								request.platformSystemId = 1;
								request.platformMediaDirectory = StateRoot() / "media";
								request.progressFile = StateRoot() / "scrape-progress.json";
								for (const LibraryItem& item : m_catalogue)
								{
									request.targets.push_back({
										.id = item.id,
										.systemId = request.platformSystemId,
										.matchedGameId = 0,
										.name = item.name,
										.region = item.region,
										.contentPath = item.launchPath,
										.mediaDirectory = request.platformMediaDirectory /
											std::to_string(item.id),
										.esDeMedia = MakeEsDeMediaLayout(
											m_screenScraperModel.mediaDirectory,
											"sample", item.launchPath),
									});
								}
								return request;
							},
							.persist = [this](const ScreenScraperPanelModel& value) {
								m_screenScraperModel = value;
							},
							.notify = [this](std::string_view message) {
								m_notifications.Push(std::string(message));
							},
							.mediaDirectorySelected = [this](StorageLocationSelection selection) {
								m_screenScraperModel.mediaDirectory = std::move(selection.path);
								m_notifications.Push("ScreenScraper media location updated");
							},
						}, m_picker.get());
				}
				SectionTitle("DSU & streaming");
				m_companionPanel.Draw(m_companionModel,
						[this](const CompanionPanelModel& model) {
							m_endpoint = MakeCompanionEndpoint(model);
					});
				break;
			case 3:
			{
				SectionTitle("Storage location");
				const std::array storagePresets{
					StorageLocationPreset{ "development", "Development drive",
						L"D:\\DevelopmentFiles\\SampleFrontend" },
					StorageLocationPreset{ "external", "E: drive",
						L"E:\\SampleFrontend" },
				};
				StorageLocationSelectorModel storageModel;
				storageModel.id = "sample-storage";
				storageModel.currentPath = m_storagePath;
				storageModel.presets = storagePresets;
				storageModel.customPicker.futureAccessToken = L"sample-storage-folder";
				if (m_picker)
				{
					(void)DrawStorageLocationSelector(storageModel, *m_picker, {
						.selected = [this](StorageLocationSelection selection) {
							m_storagePath = std::move(selection.path);
							m_notifications.Push("Storage location updated");
						},
						.failed = [this](std::string_view message) {
							m_notifications.Push(std::string(message));
						},
					});
				}
				SectionTitle("Dialogs and platform services");
				if (ShellButton("Open selection dialog"))
					m_showSelectionDialog = true;
				if (ShellButton("Open confirmation"))
					m_showConfirmation = true;
				if (ShellButton("Open text editor"))
				{
					std::strncpy(m_editorBuffer.data(), m_displayName.data(),
						m_editorBuffer.size() - 1);
					m_editorBuffer.back() = '\0';
					m_textEditorState.requestFocus = true;
					m_showTextEditor = true;
				}
				if (ShellButton("Open quick menu"))
					m_showQuickMenu = true;
				if (ShellButton("Open form editor"))
					m_showFormEditor = true;
				if (ShellButton("Open progress dialog"))
					m_showProgressDialog = true;
				if (ShellButton("Pick a folder") && m_picker && !m_picker->IsOpen())
				{
					(void)m_picker->PickFolder({}, {
						.completed = [this](std::unique_ptr<PickedItem> item) {
							m_notifications.Push(item ?
								"Selected " + item->path.string() : "Folder picker cancelled");
						},
						.failed = [this](std::string_view message) {
							m_notifications.Push(std::string(message));
						},
					});
				}
				break;
			}
			}
		}, ImGui::GetContentRegionAvail());

	if (m_showSelectionDialog)
	{
		if (!ImGui::IsPopupOpen("sample-selection"))
			ImGui::OpenPopup("sample-selection");
		const SelectionDialogModel model{
			.popupId = "sample-selection",
			.title = "Choose an item",
			.entries = {
				{ "one", "First item", "Available" },
				{ "two", "Second item", "Available" },
			},
		};
		const auto result = DrawSelectionDialog(model, context,
			CurrentWidgetTheme());
		if (result.selected || result.closed)
			m_showSelectionDialog = false;
	}
	if (m_showConfirmation)
	{
		const UnitRect confirmationPanel = CenteredPanel(context, 640.0f, 390.0f);
		DrawOverlayPanel(draw, context, confirmationPanel, CurrentWidgetTheme(), 1.0f);
		DrawOverlayHeader(draw, context, confirmationPanel, CurrentWidgetTheme(),
			"Confirmation");
		const auto result = DrawOverlayConfirmation(context, draw,
			confirmationPanel, {
				.prompt = "Apply the sample operation?",
				.details = { "This demonstrates the retained overlay confirmation." },
				.actions = { { "apply", "Apply" }, { "cancel", "Cancel" } },
				.selectedAction = m_confirmationSelection,
			});
		if (result.activatedAction)
		{
			m_confirmationSelection = *result.activatedAction;
			m_showConfirmation = false;
		}
	}
	if (m_showTextEditor)
	{
		const UnitRect editorPanel = CenteredPanel(context, 640.0f, 390.0f);
		DrawOverlayPanel(draw, context, editorPanel, CurrentWidgetTheme(), 1.0f);
		DrawOverlayHeader(draw, context, editorPanel, CurrentWidgetTheme(),
			"Text editor");
		const auto result = DrawTextEditorPanel(context, draw, editorPanel,
			m_textEditorState, m_editorBuffer.data(), m_editorBuffer.size());
		if (result.save)
		{
			std::strncpy(m_displayName.data(), m_editorBuffer.data(),
				m_displayName.size() - 1);
			m_displayName.back() = '\0';
			m_showTextEditor = false;
		}
		else if (result.cancel)
			m_showTextEditor = false;
	}
	if (m_showFormEditor)
	{
		const UnitRect formPanel = CenteredPanel(context, 760.0f, 560.0f);
		DrawOverlayPanel(draw, context, formPanel, CurrentWidgetTheme(), 1.0f);
		DrawOverlayHeader(draw, context, formPanel, CurrentWidgetTheme(),
			"Form editor");
		const std::array sections{
			FormSection{ "general", "General", {
				{ "enabled", "Enabled", {}, FormFieldKind::Toggle, m_featureEnabled },
				{ "preset", "Preset", "Balanced", FormFieldKind::Choice },
			} },
			FormSection{ "details", "Details", {
				{ "owner", "Owner", m_displayName.data(), FormFieldKind::ReadOnly },
			} },
		};
		const std::array choices{
			ChoiceItem{ "balanced", "Balanced" },
			ChoiceItem{ "quality", "Quality" },
			ChoiceItem{ "performance", "Performance" },
		};
		const auto result = DrawFormEditor(context, draw, formPanel,
			m_formEditorState, sections, choices);
		if (result.activatedField && m_formEditorState.section == 0 &&
			*result.activatedField == 0)
		{
			m_featureEnabled = !m_featureEnabled;
		}
		if (result.save || result.cancel)
			m_showFormEditor = false;
	}
	if (m_showQuickMenu)
	{
		const QuickMenuModel model{
			.windowId = "sample-quick-menu",
			.title = "Quick Menu",
			.rows = {
				{ "resume", "Return to application" },
				{ "layout", "Layout", "Primary only" },
				{ "restart", "Restart content" },
				{ "quit", "Quit content" },
			},
			.selectedRow = m_quickMenuRow,
			.choicePopupOpen = m_quickMenuChoiceOpen,
			.choiceTitle = "Layout",
			.choices = {
				{ "primary", "Primary only" },
				{ "secondary", "Secondary only" },
				{ "side", "Side by side" },
			},
			.selectedChoice = m_quickMenuChoice,
		};
		const auto result = DrawQuickMenu(model, CurrentWidgetTheme());
		if (result.activatedRow)
		{
			m_quickMenuRow = *result.activatedRow;
			if (*result.activatedRow == 0)
				m_showQuickMenu = false;
			else if (*result.activatedRow == 1)
				m_quickMenuChoiceOpen = true;
		}
		if (result.activatedChoice)
		{
			m_quickMenuChoice = *result.activatedChoice;
			m_quickMenuChoiceOpen = false;
		}
	}
	if (m_showProgressDialog)
	{
		if (!ImGui::IsPopupOpen("sample-progress"))
			ImGui::OpenPopup("sample-progress");
		if (BeginThemedModal("sample-progress", context, CurrentWidgetTheme(),
			{ 520.0f, 0.0f }))
		{
			SectionTitle("Background operation");
			DrawProgressDialogBody("Processing sample content", 0.68f,
				"The host supplies the operation and progress value.");
			if (ShellButton("Close", { 180.0f, 46.0f }))
			{
				m_showProgressDialog = false;
				ImGui::CloseCurrentPopup();
			}
			EndThemedModal();
		}
	}
}

void MinimalHost::DrawContextMenu(const ShellLayoutContext& context,
	ImDrawList* draw, const UnitRect& panel)
{
	if (!m_contextItem)
		return;
	const auto found = std::ranges::find_if(m_catalogue,
		[this](const LibraryItem& item) { return item.id == *m_contextItem; });
	if (found == m_catalogue.end())
	{
		CloseContextMenu();
		return;
	}

	std::array<char, 17> titleId{};
	const std::uint64_t contentId = found->contentId != 0 ? found->contentId : found->id;
	std::snprintf(titleId.data(), titleId.size(), "%016llX",
		static_cast<unsigned long long>(contentId));
	if (m_metadataEditor && m_metadataEditor->IsOpen())
	{
		DrawOverlayHeader(draw, context, panel, CurrentWidgetTheme(),
			m_metadataEditor->Heading(), NormalizeDisplayText(found->name),
			titleId.data(), ResolveFrontendTextFont());
		const auto event = m_metadataEditor->Draw(context, draw, panel,
			CurrentWidgetTheme(), ResolveFrontendTextFont());
		(void)event;
		return;
	}
	TitleOptionsModel model;
	model.artwork = m_contextArtwork;
	model.title = NormalizeDisplayText(found->name);
	model.titleId = titleId.data();
	model.subtitle = found->platform;
	model.metadata = found->metadata;
	model.information = {
		{ "Platform", found->platform },
		{ "Format", found->format },
		{ "Region", found->region },
		{ "Version", std::to_string(found->version) },
	};
	model.detailControllerScroll = std::exchange(m_contextDetailScroll, 0.0f);
	model.actions = MakeDefaultTitleOptionActions(m_favorites.contains(found->id));
	const TitleOptionsResult result = DrawTitleOptionsView(context, draw, panel,
		m_titleOptionsState, model, ResolveFrontendTextFont());
	if (result.activatedAction)
		ActivateTitleOption(*result.activatedAction);
	if (result.closeRequested)
		CloseContextMenu();
}

void MinimalHost::DrawInputMapper(const ShellLayoutContext& context,
	ImDrawList* draw)
{
	if (!m_inputMapper.IsOpen())
		OpenInputMapper(m_mapperScope == MapperScope::Title ? m_contextItem :
			std::optional<ItemId>{});
	const InputMapperResult result = m_inputMapper.Draw(context, draw,
		m_mapperFrameInput, ResolveFrontendTextFont());
	m_mapperFrameInput = {};
	if (!result.error.empty())
		m_notifications.Push(result.error);
	if (result.saved)
		m_notifications.Push(m_mapperScope == MapperScope::Title ?
			"Per-title controller profile saved" : "Global controller profiles saved");
	if (result.saved || result.cancelled || !m_inputMapper.IsOpen())
	{
		const MapperScope scope = std::exchange(m_mapperScope, MapperScope::None);
		m_inputMapper.Close();
		for (auto& repeat : m_mapperRepeat)
			repeat.Reset();
		if (scope == MapperScope::Global)
			m_activePage.clear();
	}
}

void MinimalHost::ActivateTitleOption(std::string_view action)
{
	if (!m_contextItem)
		return;
	if (action == "start")
	{
		(void)RequestLaunch(*m_contextItem);
		CloseContextMenu();
	}
	else if (action == "favorite")
	{
		if (!m_favorites.erase(*m_contextItem))
			m_favorites.insert(*m_contextItem);
	}
	else if (action == "metadata")
	{
		OpenMetadataEditor();
	}
	else if (action == "controller-mapping")
	{
		OpenInputMapper(m_contextItem);
	}
	else if (action == "refresh")
	{
		m_notifications.Push("Sample catalogue refreshed");
	}
}

void MinimalHost::CloseContextMenu()
{
	if (m_metadataEditor && m_metadataEditor->IsOpen())
		m_metadataEditor->Close();
	if (m_contextArtwork)
	{
		ReleaseTexture(m_contextArtwork);
		m_contextArtwork = {};
	}
	if (m_mapperScope == MapperScope::Title)
	{
		m_inputMapper.Close();
		m_mapperScope = MapperScope::None;
	}
	m_contextItem.reset();
	m_titleOptionsState = {};
}

void MinimalHost::OpenInputMapper(std::optional<ItemId> item)
{
	m_inputMapper.Close();
	m_mapperScope = item ? MapperScope::Title : MapperScope::Global;
	m_mapperFrameInput = {};
	for (auto& repeat : m_mapperRepeat)
		repeat.Reset();
	m_inputMapper.Open(m_inputMappingHost,
		item ? std::optional<std::uint64_t>(*item) : std::nullopt, 0);
}

void MinimalHost::OpenMetadataEditor()
{
	if (!m_contextItem || !m_metadataEditor)
		return;
	const auto found = std::find_if(m_catalogue.begin(), m_catalogue.end(),
		[this](const LibraryItem& item) { return item.id == *m_contextItem; });
	if (found == m_catalogue.end())
		return;
	const std::filesystem::path recordPath = StateRoot() / "metadata" /
		(std::to_string(found->id) + ".json");
	GameMetadataRecord record{
		.itemId = found->id,
		.title = found->name,
		.metadata = found->metadata,
	};
	if (const auto saved = LoadGameMetadataRecord(recordPath))
		record = *saved;
	ScreenScraperCredentials account;
	if (m_credentials)
		account = m_credentials->Load();
	ScreenScraperSearchRequest search{
		.account = std::move(account),
		.systemId = 1,
		.platformName = found->platform,
		.regionHint = found->region,
		.previewDirectory = StateRoot() / "metadata" / ".search",
	};
	m_metadataEditor->Open({
		.record = std::move(record),
		.defaultTitle = found->name,
	}, {
		.listArtwork = ScreenScraperArtwork::Box2D,
		.detailArtwork = ScreenScraperArtwork::FanArt,
		.searchRequest = std::move(search),
	}, {
		.loadTexture = [this](const std::filesystem::path& path) {
			return LoadTexture(path);
		},
		.save = [this, recordPath](const GameMetadataRecord& saved, bool) {
			const bool ok = SaveGameMetadataRecordAtomic(recordPath, saved);
			m_notifications.Push(ok ? "Metadata saved" : "Could not save metadata");
			return ok;
		},
		.notify = [this](std::string_view message) {
			m_notifications.Push(std::string(message));
		},
	});
}

MinimalFrontend::MinimalFrontend()
	: m_screenScraper(CreateScreenScraperService()),
	  m_companion(CreateCompanionService())
{
	FrontendConfiguration configuration = MakeDefaultFrontendConfiguration();
	configuration.applicationName = "Sample Frontend";
	configuration.platformName = "Sample Library";
	m_frontend = std::make_unique<Frontend>(m_host, *m_screenScraper, *m_companion,
		std::move(configuration));
	m_host.AttachFrontend(m_frontend.get());
	m_renderer = std::make_unique<ShellRenderer>(m_host);
}

MinimalFrontend::~MinimalFrontend()
{
	Shutdown();
}

void MinimalFrontend::Initialize()
{
	if (m_initialized)
		return;
	InitializeNativeTextInput({
		.contextName = "Reusable frontend sample",
		.log = [this](LogLevel level, std::string_view message) {
			m_host.Log(level, message);
		},
	});
	m_host.AttachScreenScraper(*m_screenScraper);
	m_frontend->Initialize();
	m_initialized = true;
}

void MinimalFrontend::Shutdown()
{
	if (!m_initialized)
		return;
	m_frontend->Shutdown();
	m_host.AttachFrontend(nullptr);
	ShutdownNativeTextInput();
	m_initialized = false;
}

void MinimalFrontend::DrawFrame(const FrameInput& input,
	const ShellPresentation& presentation)
{
	const auto hasCommandInput = [](const FrameInput& value) {
		return value.up || value.down || value.left || value.right || value.accept ||
			value.back || value.context || value.alternate || value.menu || value.view ||
			value.leftShoulder || value.rightShoulder || value.pointerPressed ||
			std::abs(value.leftStickX) > 0.2f ||
			std::abs(value.leftStickY) > 0.2f ||
			std::abs(value.rightStickX) > 0.2f ||
			std::abs(value.rightStickY) > 0.2f;
	};
	BeginNativeTextInputFrame();
	const ShellTheme& theme = presentation.customTheme ? *presentation.customTheme :
		ShellThemes()[static_cast<std::size_t>(std::clamp(presentation.themeIndex,
			0, static_cast<int>(ShellThemes().size()) - 1))];
	BeginWidgetFrame(theme, {
		.accept = input.accept,
		.back = input.back,
		.up = input.up,
		.down = input.down,
		.left = input.left,
		.right = input.right,
		.leftShoulder = input.leftShoulder,
		.rightShoulder = input.rightShoulder,
	}, {
		.accept = m_previousInput.accept,
		.back = m_previousInput.back,
		.up = m_previousInput.up,
		.down = m_previousInput.down,
		.left = m_previousInput.left,
		.right = m_previousInput.right,
		.leftShoulder = m_previousInput.leftShoulder,
		.rightShoulder = m_previousInput.rightShoulder,
	}, m_host.OwnsOverlayInput());
	const bool overlayOwnedAtFrameStart = m_host.OwnsOverlayInput();
	if (!m_host.HandleOverlayInput(input, m_previousInput) &&
		!m_shellInputReleaseBarrier)
	{
		m_frontend->HandleInput(input);
	}
	m_renderer->Draw(*m_frontend, presentation, input.deltaSeconds);
	m_host.DrawOverlayPages();
	const bool overlayOwnedAtFrameEnd = m_host.OwnsOverlayInput();
	if (overlayOwnedAtFrameStart && !overlayOwnedAtFrameEnd)
		m_shellInputReleaseBarrier = true;
	if (!overlayOwnedAtFrameEnd && m_shellInputReleaseBarrier &&
		!hasCommandInput(input))
	{
		// Resume shell input after the closing command is released.
		m_frontend->HandleInput(input);
		m_shellInputReleaseBarrier = false;
	}
	EndWidgetFrame();
	EndNativeTextInputFrame();
	m_previousInput = input;
}
}
