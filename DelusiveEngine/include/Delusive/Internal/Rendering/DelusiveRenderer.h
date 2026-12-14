#pragma once
#include <glm/glm.hpp>
#include <GL/glew.h>
#include <memory>
#include <vector>
#include <stack>
#include <Delusive/Internal/Rendering/Shader.h>
#include <Delusive/Internal/Rendering/Font.h>

struct RenderCommand;
class TextureManager;
class Agent;

class DelusiveRenderer {
public:
	DelusiveRenderer();
	~DelusiveRenderer();

	void Init();
	void InitTextRenderer();
	void Clear();
	void Shutdown();

	void SetViewProjection(const glm::mat4& view, const glm::mat4& projection) { this->view = view; this->projection = projection; }

	void GenerateProjection();
	void OnResize(int width, int height);
	void GetWindowSize(int&, int&);
	const glm::mat4& GetProjection() const;

	//Draw functions
	GLuint GetTexture(const std::string&);
	glm::ivec2 GetTextureSize(const std::string&);
	Shader* GetDefaultShader();
	void Submit(const RenderCommand&);
	void Flush();
	//Draw calls the last Flush made
	int GetBatchCount() const { return batchCount; }

	GLuint CreateFallbackWhiteTexture();
	glm::mat4 GetUIProjection();
	void BeginUIRenderPass();
	void EndUIRenderPass();

	Shader* GetDefaultUIShader();

	//Drawing tools
	void PushAlpha(float);
	void PopAlpha();
	float GetAlpha() const { return currentAlpha; }

	void DebugDrawLine(glm::vec2, glm::vec2, glm::vec4);
	void DebugDrawRect(glm::vec2, float, glm::vec4);
	void DrawText(const std::string&, glm::vec2, float, glm::vec4, const glm::mat4&);
	void DrawRect(
		const glm::vec2& pos,            // Bottom-left or top-left corner
		const glm::vec2& size,           // Width, height
		const glm::vec4& color,          // RGBA color
		const glm::mat4& projection,     // UI projection matrix
		Shader* shader = nullptr,        // Optional shader (uses default if null)
		GLuint texture = 0               // Optional texture (0 = no texture)
	);

	//Camera stuff
	float GetPixelScale();

    //Thumbnail generation
    GLuint RenderAgentToTexture(Agent&, int, int);
private:
	//One corner of a batched quad, already in world (or UI) space
	struct BatchVertex {
		glm::vec2 position;
		glm::vec2 uv;
		glm::vec4 color;
		float flash;
	};
	static constexpr int MAX_BATCH_QUADS = 1024;

	std::unique_ptr<TextureManager> textureManager;
	std::vector<RenderCommand> commands;
	std::vector<BatchVertex> batchVertices;
	int batchCount = 0;

	glm::mat4 projection;
	glm::mat4 view;
	int width = 800;
	int height = 600;

	float currentAlpha = 1.0f;
	std::stack<float> alphaStack;

	//Text stuff
	GLuint textVAO = 0;
	GLuint textVBO = 0;
	std::vector<glm::vec4> textVertices;

	//Rect stuff
	GLuint quadVAO = 0;
	GLuint quadVBO = 0;

	//Sprite batch
	GLuint batchVAO = 0;
	GLuint batchVBO = 0;
	GLuint batchEBO = 0;

	std::unique_ptr<Shader> defaultShader;
	std::unique_ptr<Shader> textShader; // Make sure Shader is included
	std::unique_ptr<Shader> uiShader;
	std::unique_ptr<Font> defaultFont;

	void InitBatch();
	void AddQuad(const RenderCommand&);
	void DrawBatch(const Shader&, GLuint textureID, bool isUI);
};