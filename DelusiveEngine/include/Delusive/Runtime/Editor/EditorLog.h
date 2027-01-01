#pragma once
#include <deque>
#include <iosfwd>
#include <memory>
#include <mutex>
#include <string>

//Keeps what the engine prints to std::cout and std::cerr, so the editor can show it.
//Everything still reaches the console too.
class EditorLog {
public:
	struct Line {
		std::string text;
		bool error = false;
	};

	EditorLog();
	~EditorLog();
	EditorLog(const EditorLog&) = delete;
	EditorLog& operator=(const EditorLog&) = delete;

	void Clear();
	//Errors printed since the panel last showed them
	int UnseenErrors() const { return unseenErrors; }

	//The Log window; open is its close button
	void DrawImGui(bool* open);

private:
	class Tee;

	std::mutex mutex;
	std::deque<Line> lines;
	int unseenErrors = 0;
	bool scrollToEnd = false;

	std::unique_ptr<Tee> out;
	std::unique_ptr<Tee> err;

	void Add(std::string text, bool error);
};
