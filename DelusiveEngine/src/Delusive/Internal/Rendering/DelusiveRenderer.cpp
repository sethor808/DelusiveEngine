#include <Delusive/Internal/Rendering/DelusiveRenderer.h>
#include <Delusive/Internal/Rendering/TextureManager.h>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <Delusive/Runtime/Core/DelusiveData.h>
#include <Delusive/Runtime/Agents/Agent.h>
#include <algorithm>
#include <cstddef>

DelusiveRenderer::DelusiveRenderer() 
	: textureManager(std::make_unique<TextureManager>())
{

}

DelusiveRenderer::~DelusiveRenderer() {
	Shutdown();
}

void DelusiveRenderer::Init() {
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	// Query current GL viewport/drawable size (works even if window was created elsewhere)
	GLint vp[4] = { 0,0,800,600 };
	glGetIntegerv(GL_VIEWPORT, vp);
	// vp[2] = width, vp[3] = height
	width = vp[2];
	height = vp[3];

	// Ensure viewport is set and projection generated for the actual drawable
	glViewport(0, 0, width, height);
	GenerateProjection();

	float quadVertices[] = {
		// positions   // texCoords
		-0.5f,  0.5f,     0.0f, 1.0f,
	 0.5f, -0.5f,     1.0f, 0.0f,
	-0.5f, -0.5f,     0.0f, 0.0f,

	-0.5f,  0.5f,     0.0f, 1.0f,
	 0.5f,  0.5f,     1.0f, 1.0f,
	 0.5f, -0.5f,     1.0f, 0.0f
	};

	glGenVertexArrays(1, &quadVAO);
	glGenBuffers(1, &quadVBO);

	glBindVertexArray(quadVAO);
	glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
	glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);

	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
	glEnableVertexAttribArray(0);

	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
	glEnableVertexAttribArray(1);

	glBindVertexArray(0);

	InitBatch();
	InitTextRenderer();
}

void DelusiveRenderer::InitBatch() {
	glGenVertexArrays(1, &batchVAO);
	glGenBuffers(1, &batchVBO);
	glGenBuffers(1, &batchEBO);

	glBindVertexArray(batchVAO);
	glBindBuffer(GL_ARRAY_BUFFER, batchVBO);
	glBufferData(GL_ARRAY_BUFFER, MAX_BATCH_QUADS * 4 * sizeof(BatchVertex), nullptr, GL_STREAM_DRAW);

	//Every quad uses the same two triangles over its own four corners
	std::vector<GLuint> indices;
	indices.reserve(MAX_BATCH_QUADS * 6);
	for (GLuint quad = 0; quad < MAX_BATCH_QUADS; ++quad) {
		const GLuint first = quad * 4;
		indices.insert(indices.end(), { first, first + 1, first + 2, first + 2, first + 3, first });
	}
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, batchEBO);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint), indices.data(), GL_STATIC_DRAW);

	const GLsizei stride = sizeof(BatchVertex);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(BatchVertex, position));
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(BatchVertex, uv));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(BatchVertex, color));
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(BatchVertex, flash));
	glEnableVertexAttribArray(3);

	glBindVertexArray(0);
	batchVertices.reserve(MAX_BATCH_QUADS * 4);
}

void DelusiveRenderer::Clear() {
	glClearColor(0.1f, 0.1f, 0.15f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);
}

GLuint DelusiveRenderer::CreateFallbackWhiteTexture() {
	static GLuint fallbackTex = 0;
	if (fallbackTex == 0) {
		std::cout << "Creating tex" <<std::endl;
		glGenTextures(1, &fallbackTex);
		glBindTexture(GL_TEXTURE_2D, fallbackTex);
		uint8_t whitePixel[4] = { 255, 255, 255, 255 };
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, whitePixel);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	}
	return fallbackTex;
}

void DelusiveRenderer::GenerateProjection() {
	float halfWidthUnits = width / (2.0f * DELUSIVE_PIXEL_SCALE);
	float halfHeightUnits = height / (2.0f * DELUSIVE_PIXEL_SCALE);
	projection = glm::ortho(
		-halfWidthUnits, halfWidthUnits,
		-halfHeightUnits, halfHeightUnits,
		-1.0f, 1.0f
	);
}

void DelusiveRenderer::GetWindowSize(int& _width, int& _height) {
	_width = width;
	_height = height;
}

void DelusiveRenderer::OnResize(int _width, int _height) {
	width = _width;
	height = _height;
	glViewport(0, 0, _width, _height);
	GenerateProjection();
}

float DelusiveRenderer::GetPixelScale() {
	return DELUSIVE_PIXEL_SCALE;
}

void DelusiveRenderer::Shutdown() {
	if (quadVBO) glDeleteBuffers(1, &quadVBO);
	if (quadVAO) glDeleteVertexArrays(1, &quadVAO);
	quadVBO = quadVAO = 0;

	if (batchEBO) glDeleteBuffers(1, &batchEBO);
	if (batchVBO) glDeleteBuffers(1, &batchVBO);
	if (batchVAO) glDeleteVertexArrays(1, &batchVAO);
	batchEBO = batchVBO = batchVAO = 0;

	if (textVBO) glDeleteBuffers(1, &textVBO);
	if (textVAO) glDeleteVertexArrays(1, &textVAO);
	textVBO = textVAO = 0;

	textureManager->UnloadAll();
}

GLuint DelusiveRenderer::GetTexture(const std::string& path) {
	return textureManager->Load(path);
}

glm::ivec2 DelusiveRenderer::GetTextureSize(const std::string& path) {
	return textureManager->GetSize(path);
}

Shader* DelusiveRenderer::GetDefaultShader() {
	const std::string& shaderVert = DEFAULT_VERT;
	const std::string& shaderFrag = DEFAULT_FRAG;
	if (!defaultShader.get()) {
		defaultShader = std::make_unique<Shader>(
			shaderVert.c_str(),
			shaderFrag.c_str()
		);
	}

	return defaultShader.get();
}

void DelusiveRenderer::PushAlpha(float alpha) {
	alphaStack.push(currentAlpha);
	currentAlpha *= alpha;  // multiply for cumulative fade (e.g. parent and child transparency)
}

void DelusiveRenderer::PopAlpha() {
	if (alphaStack.empty()) {
		currentAlpha = 1.0f;
		return;
	}
	currentAlpha = alphaStack.top();
	alphaStack.pop();
}

void DelusiveRenderer::Submit(const RenderCommand& cmd) {
	//Commands draw later in Flush, so the alpha active now is baked into each one
	commands.push_back(cmd);
	commands.back().color.a *= currentAlpha;
}

void DelusiveRenderer::Flush() {
	std::stable_sort(commands.begin(), commands.end(),
		[](const RenderCommand& a, const RenderCommand& b) {
			if (a.isUI != b.isUI) return a.isUI < b.isUI;
			//Submission order within a layer: children land on their UI parents and the scene's
			//depth sort holds across textures
			return a.layer < b.layer;
		});

	Shader* shader = GetDefaultShader();
	shader->Use();
	shader->SetInt("tex", 0);
	glActiveTexture(GL_TEXTURE0);
	glBindVertexArray(batchVAO);
	glBindBuffer(GL_ARRAY_BUFFER, batchVBO);
	batchCount = 0;

	//Neighbouring commands that share a texture and pass go out as one draw
	for (size_t i = 0; i < commands.size(); ++i) {
		const RenderCommand& cmd = commands[i];
		AddQuad(cmd);

		const bool last = i + 1 == commands.size();
		if (last || commands[i + 1].textureID != cmd.textureID || commands[i + 1].isUI != cmd.isUI ||
			batchVertices.size() >= MAX_BATCH_QUADS * 4) {
			DrawBatch(*shader, cmd.textureID, cmd.isUI);
		}
	}

	glBindVertexArray(0);
	commands.clear();
}

void DelusiveRenderer::AddQuad(const RenderCommand& cmd) {
	//Unit quad corners (x, y) with their uvs (z, w), moved to world space on the CPU
	static const glm::vec4 corners[4] = {
		{ -0.5f, -0.5f, 0.0f, 0.0f },
		{ 0.5f, -0.5f, 1.0f, 0.0f },
		{ 0.5f, 0.5f, 1.0f, 1.0f },
		{ -0.5f, 0.5f, 0.0f, 1.0f },
	};
	for (const glm::vec4& corner : corners) {
		const glm::vec4 position = cmd.modelMatrix * glm::vec4(corner.x, corner.y, 0.0f, 1.0f);
		batchVertices.push_back({ glm::vec2(position), glm::vec2(corner.z, corner.w), cmd.color, cmd.flash });
	}
}

void DelusiveRenderer::DrawBatch(const Shader& shader, GLuint textureID, bool isUI) {
	shader.SetMat4("viewProjection", isUI ? GetUIProjection() : projection * view);
	glBindTexture(GL_TEXTURE_2D, textureID);

	//Orphan the old buffer so the driver never waits on the previous draw
	glBufferData(GL_ARRAY_BUFFER, MAX_BATCH_QUADS * 4 * sizeof(BatchVertex), nullptr, GL_STREAM_DRAW);
	glBufferSubData(GL_ARRAY_BUFFER, 0, batchVertices.size() * sizeof(BatchVertex), batchVertices.data());
	glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(batchVertices.size() / 4 * 6), GL_UNSIGNED_INT, nullptr);
	++batchCount;

	batchVertices.clear();
}

const glm::mat4& DelusiveRenderer::GetProjection() const{
	return projection;
}

#pragma region UI space

//Units per reference pixel stay fixed; a bigger or smaller screen scales all of them
static float UnitPixelsFor(const glm::vec2& screen) {
	return DELUSIVE_PIXEL_SCALE * std::min(screen.x / UI_REFERENCE_WIDTH, screen.y / UI_REFERENCE_HEIGHT);
}

glm::vec2 DelusiveRenderer::GetUIScreenSize() const {
	if (uiPreviewSize.x > 0 && uiPreviewSize.y > 0) return glm::vec2(uiPreviewSize);
	//A minimised window reports zero
	return glm::max(glm::vec2(width, height), glm::vec2(1.0f));
}

glm::vec2 DelusiveRenderer::GetUIHalfExtents() const {
	const glm::vec2 screen = GetUIScreenSize();
	return screen / (2.0f * UnitPixelsFor(screen));
}

glm::vec2 DelusiveRenderer::GetUIMargin() const {
	const glm::vec2 referenceHalf = glm::vec2(UI_REFERENCE_WIDTH, UI_REFERENCE_HEIGHT) / (2.0f * DELUSIVE_PIXEL_SCALE);
	return glm::max(GetUIHalfExtents() - referenceHalf, glm::vec2(0.0f));
}

float DelusiveRenderer::GetUIUnitPixels() const {
	const glm::vec2 screen = GetUIScreenSize();
	//A preview screen is shrunk or grown to fit inside the window
	const glm::vec2 window = glm::max(glm::vec2(width, height), glm::vec2(1.0f));
	const float fit = std::min(window.x / screen.x, window.y / screen.y);
	return UnitPixelsFor(screen) * fit;
}

glm::mat4 DelusiveRenderer::GetUIProjection() const {
	const glm::vec2 half = glm::vec2(width, height) / (2.0f * GetUIUnitPixels());
	return glm::ortho(-half.x, half.x, -half.y, half.y, -1.0f, 1.0f);
}

glm::vec2 DelusiveRenderer::ScreenToUI(const glm::vec2& pixel) const {
	return glm::vec2(pixel.x - width / 2.0f, height / 2.0f - pixel.y) / GetUIUnitPixels();
}

#pragma endregion

void DelusiveRenderer::BeginUIRenderPass() {
	glDisable(GL_DEPTH_TEST);
}

void DelusiveRenderer::EndUIRenderPass() {
	glEnable(GL_DEPTH_TEST);
}

void DelusiveRenderer::DebugDrawLine(glm::vec2 a, glm::vec2 b, glm::vec4 color) {
	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadMatrixf(&projection[0][0]);

	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();

	glDisable(GL_TEXTURE_2D);
	glColor4f(color.r, color.g, color.b, color.a);

	glBegin(GL_LINES);
	glVertex2f(a.x, a.y);
	glVertex2f(b.x, b.y);
	glEnd();

	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
	glMatrixMode(GL_MODELVIEW);
}

void DelusiveRenderer::DebugDrawRect(glm::vec2 center, float size, glm::vec4 color) {
	float halfSize = size * 0.5f;
	glm::vec2 topLeft = center + glm::vec2(-halfSize, halfSize);
	glm::vec2 topRight = center + glm::vec2(halfSize, halfSize);
	glm::vec2 bottomRight = center + glm::vec2(halfSize, -halfSize);
	glm::vec2 bottomLeft = center + glm::vec2(-halfSize, -halfSize);

	DebugDrawLine(topLeft, topRight, color);
	DebugDrawLine(topRight, bottomRight, color);
	DebugDrawLine(bottomRight, bottomLeft, color);
	DebugDrawLine(bottomLeft, topLeft, color);
}

void DelusiveRenderer::InitTextRenderer() {
	// Generate VAO/VBO
	glGenVertexArrays(1, &textVAO);
	glGenBuffers(1, &textVBO);

	glBindVertexArray(textVAO);
	glBindBuffer(GL_ARRAY_BUFFER, textVBO);
	glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 6 * 4, nullptr, GL_DYNAMIC_DRAW);

	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindVertexArray(0);

	// Load text shader (managed by unique_ptr)
	textShader = std::make_unique<Shader>(DEFAULT_TEXT_VERT, DEFAULT_TEXT_FRAG);
	textShader->Use();
	textShader->SetInt("text", 0); // instead of raw glUniform1i

	// Load default font (also managed by unique_ptr)
	defaultFont = std::make_unique<Font>();
	if (!defaultFont->LoadFromFile(DEFAULT_FONT, 48)) {
		std::cerr << "Failed to load default font!\n";
	}
}

void DelusiveRenderer::DrawText(const std::string& text, glm::vec2 position, float size, glm::vec4 color, const glm::mat4& proj) {
	if (!defaultFont || !textShader) return;

	textVertices.clear();
	defaultFont->AppendQuads(text, position, size, textVertices);

	textShader->Use();
	textShader->SetMat4("projection", proj);
	textShader->SetMat4("model", glm::mat4(1.0f));
	textShader->SetVec4("uColor", color);

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, defaultFont->GetAtlas());
	glBindVertexArray(textVAO);
	glBindBuffer(GL_ARRAY_BUFFER, textVBO);
	glBufferData(GL_ARRAY_BUFFER, textVertices.size() * sizeof(glm::vec4), textVertices.data(), GL_STREAM_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(textVertices.size()));

	glBindVertexArray(0);
	glBindTexture(GL_TEXTURE_2D, 0);
}

Shader* DelusiveRenderer::GetDefaultUIShader() {

	if (!uiShader.get()) {
		uiShader = std::make_unique<Shader>(
			"../assets/shaders/ui.vert",
			"../assets/shaders/ui.frag"
		);
	}

	return uiShader.get();
}

void DelusiveRenderer::DrawRect(const glm::vec2& pos, const glm::vec2& size, const glm::vec4& color,
	const glm::mat4& projection, Shader* shader, GLuint texture) {

	Shader* usedShader = shader ? shader : uiShader.get();
	usedShader->Use();
	usedShader->SetMat4("uProjection", projection);
	usedShader->SetVec2("uPos", pos);
	usedShader->SetVec2("uSize", size);
	usedShader->SetVec4("uColor", color);
	usedShader->SetInt("uTexture", 0);

	if (texture != 0) {
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture);
	}

	glBindVertexArray(quadVAO);
	glDrawArrays(GL_TRIANGLES, 0, 6);
	glBindVertexArray(0);
}

GLuint DelusiveRenderer::RenderAgentToTexture(Agent& agent, int width, int height) {
    GLuint framebuffer = 0;
    GLuint textureColorbuffer = 0;
    GLuint rbo = 0;

    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);

    // Create texture
    glGenTextures(1, &textureColorbuffer);
    glBindTexture(GL_TEXTURE_2D, textureColorbuffer);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGB,
        width,
        height,
        0,
        GL_RGB,
        GL_UNSIGNED_BYTE,
        nullptr
    );
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glFramebufferTexture2D(
        GL_FRAMEBUFFER,
        GL_COLOR_ATTACHMENT0,
        GL_TEXTURE_2D,
        textureColorbuffer,
        0
    );

    // Depth buffer (optional but safe)
    glGenRenderbuffers(1, &rbo);
    glBindRenderbuffer(GL_RENDERBUFFER, rbo);
    glRenderbufferStorage(
        GL_RENDERBUFFER,
        GL_DEPTH24_STENCIL8,
        width,
        height
    );
    glFramebufferRenderbuffer(
        GL_FRAMEBUFFER,
        GL_DEPTH_STENCIL_ATTACHMENT,
        GL_RENDERBUFFER,
        rbo
    );

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[DelusiveRenderer] Framebuffer incomplete!" << std::endl;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return 0;
    }

    // Save previous viewport
    GLint prevViewport[4];
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    glViewport(0, 0, width, height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);

    glClearColor(0.15f, 0.15f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    float halfWidthUnits = width / (2.0f * DELUSIVE_PIXEL_SCALE);
    float halfHeightUnits = height / (2.0f * DELUSIVE_PIXEL_SCALE);

    glm::mat4 projection = glm::ortho(
        -halfWidthUnits, halfWidthUnits,
        -halfHeightUnits, halfHeightUnits,
        -1.0f, 1.0f
    );

    agent.Draw(projection);

    // Restore state
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(
        prevViewport[0],
        prevViewport[1],
        prevViewport[2],
        prevViewport[3]
    );

    glEnable(GL_BLEND);

    glDeleteRenderbuffers(1, &rbo);
    glDeleteFramebuffers(1, &framebuffer);

    return textureColorbuffer;
}