#include <Delusive/Runtime/Editor/EditorLog.h>
#include <imgui/imgui.h>
#include <iostream>
#include <streambuf>

namespace {
	constexpr size_t MaxLines = 2000;
}

//Passes everything on to the stream's own buffer and hands each finished line to the log
class EditorLog::Tee : public std::streambuf {
public:
	Tee(std::ostream& stream, EditorLog& log, bool error)
		: stream(stream), forward(stream.rdbuf()), log(log), error(error) {
		stream.rdbuf(this);
	}
	~Tee() override {
		stream.rdbuf(forward);
	}

protected:
	int overflow(int c) override {
		if (c == traits_type::eof()) return traits_type::not_eof(c);
		forward->sputc(static_cast<char>(c));
		Put(static_cast<char>(c));
		return c;
	}

	std::streamsize xsputn(const char* s, std::streamsize n) override {
		forward->sputn(s, n);
		for (std::streamsize i = 0; i < n; ++i) Put(s[i]);
		return n;
	}

	int sync() override {
		return forward->pubsync();
	}

private:
	std::ostream& stream;
	std::streambuf* forward;
	EditorLog& log;
	bool error;
	std::string pending;

	void Put(char c) {
		if (c != '\n') {
			pending += c;
			return;
		}
		log.Add(std::move(pending), error);
		pending.clear();
	}
};

EditorLog::EditorLog()
	: out(std::make_unique<Tee>(std::cout, *this, false)), err(std::make_unique<Tee>(std::cerr, *this, true)) {
}

EditorLog::~EditorLog() = default;

void EditorLog::Add(std::string text, bool error) {
	std::lock_guard<std::mutex> lock(mutex);
	lines.push_back({ std::move(text), error });
	if (lines.size() > MaxLines) lines.pop_front();
	if (error) ++unseenErrors;
	scrollToEnd = true;
}

void EditorLog::Clear() {
	std::lock_guard<std::mutex> lock(mutex);
	lines.clear();
	unseenErrors = 0;
}

void EditorLog::DrawImGui(bool* open) {
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x * 0.5f, viewport->WorkSize.y * 0.3f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.25f, viewport->WorkPos.y + viewport->WorkSize.y * 0.65f), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin("Log###EditorLog", open)) {
		ImGui::End();
		return;
	}

	if (ImGui::Button("Clear")) Clear();
	ImGui::SameLine();
	ImGui::TextDisabled("Messages and errors the engine printed; errors in red");
	ImGui::Separator();

	ImGui::BeginChild("Lines", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
	{
		std::lock_guard<std::mutex> lock(mutex);
		//Follow new lines only while already at the bottom, so reading back stays put
		const bool atEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
		for (const Line& line : lines) {
			if (line.error) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f));
			ImGui::TextUnformatted(line.text.c_str());
			if (line.error) ImGui::PopStyleColor();
		}
		if (scrollToEnd && atEnd) ImGui::SetScrollHereY(1.0f);
		scrollToEnd = false;
		unseenErrors = 0;
	}
	ImGui::EndChild();
	ImGui::End();
}
