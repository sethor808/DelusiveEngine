#pragma once
#include <string>
#include <Delusive/Internal/Rendering/Texture.h>
#include <Delusive/Internal/Rendering/Shader.h>
#include <Delusive/Internal/Rendering/Font.h>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <Delusive/Scripting/BehaviourScript.h>
#include <Delusive/Runtime/Scripting/ScriptManager.h>
#include <Delusive/Scripting/UIScript.h>
#include <Delusive/Runtime/Core/UUID.h>
#include <Delusive/Runtime/UI/UIElement.h>
#include <Delusive/Runtime/Core/IDLink.h>
#include <memory>
#include <iostream>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

struct RenderCommand {
    glm::mat4 modelMatrix;
    glm::vec4 color;
    uint32_t textureID;
    int layer;
    bool isUI;
    //0-1 blend toward white, for hit flashes
    float flash = 0.0f;
};

struct DelusiveTexture {
	std::string texturePath = "";
    uint32_t textureID = 0;
};

struct DelusiveFont {
    std::string fontPath = "";
    std::string previousFontPath = "";
    float fontSize = 16.0f;            // desired draw size in pixels (runtime scaling)
    float loadedPixelHeight = 0.0f;    // the pixel height used to load glyphs

    uint32_t VAO = 0, VBO = 0;
    Shader* shader = nullptr;
    std::unique_ptr<Font> font;        // your Font class (owns glyph textures/metrics)
    std::vector<glm::vec4> vertices;   // reused each draw

    DelusiveFont() = default;
    ~DelusiveFont() { Cleanup(); }

    void Cleanup() {
        if (VAO) { glDeleteVertexArrays(1, &VAO); VAO = 0; }
        if (VBO) { glDeleteBuffers(1, &VBO); VBO = 0; }
        if (shader) { delete shader; shader = nullptr; }
        font.reset();
    }

    // Create VAO/VBO and set sampler uniform (call after GL context ready)
    void Init(const std::string& shaderVert = DEFAULT_TEXT_VERT,
        const std::string& shaderFrag = DEFAULT_TEXT_FRAG)
    {
        // cleanup any leftover GL objects
        Cleanup();

        shader = new Shader(shaderVert.c_str(), shaderFrag.c_str());
        shader->Use();

        // Ensure sampler 'tex' uses texture unit 0
        GLint loc = glGetUniformLocation(shader->GetID(), "tex");
        if (loc >= 0) glUniform1i(loc, 0);

        // Create a dynamic VBO sized for a single glyph quad (6 verts * 4 floats)
        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &VBO);

        glBindVertexArray(VAO);
        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 6 * 4, nullptr, GL_DYNAMIC_DRAW);

        // layout matches your text.vert expectations:
        // location 0 = vec2 position, location 1 = vec2 uv
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);

        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));

        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindVertexArray(0);
    }

    // Load/reload font atlas. Calls Init() if GL objects are missing.
    bool SetFont(const std::string& path, float pixelHeight) {
        fontPath = path;

        if (!shader || VAO == 0 || VBO == 0) {
            Init();
        }

        // Important for glyph uploads
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

        auto tmp = std::make_unique<Font>();
        if (!tmp->LoadFromFile(path, pixelHeight)) {
            std::cerr << "[DelusiveFont] Failed to load font: " << path << std::endl;
            return false;
        }

        font = std::move(tmp);
        loadedPixelHeight = pixelHeight;

        // If caller hasn't set a runtime fontSize, default it to loaded height
        if (fontSize <= 0.0f) fontSize = loadedPixelHeight;

        return true;
    }

    // Copy values and re-init GL objects + atlas
    void CloneFrom(const DelusiveFont& other) {
        fontPath = other.fontPath;
        previousFontPath = other.previousFontPath;
        fontSize = other.fontSize;
        loadedPixelHeight = other.loadedPixelHeight;

        Init();
        if (!fontPath.empty()) {
            SetFont(fontPath, loadedPixelHeight > 0.0f ? loadedPixelHeight : fontSize);
        }
    }

    // Draw uses the exact math your original UILabel used (bearing, size, advance)
    // projection is the UI projection, in units
    void DrawText(const std::string& text,
        const glm::vec2& position,
        const glm::vec4& color,
        const glm::mat4& projection)
    {
        if (!shader || !font) return;

        // enable blending for glyphs (simple management: enable if disabled, then restore)
        GLboolean wasBlend = glIsEnabled(GL_BLEND);
        if (!wasBlend) glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        shader->Use();
        shader->SetMat4("projection", glm::value_ptr(projection));
        shader->SetVec4("uColor", color);

        // identity model (positions are screen-space)
        glm::mat4 model(1.0f);
        shader->SetMat4("model", glm::value_ptr(model));

        //Whole string in one upload and one draw from the font atlas; fontSize is in reference pixels, the UI in units
        const float s = ((loadedPixelHeight > 0.0f) ? (fontSize / loadedPixelHeight) : 1.0f) / DELUSIVE_PIXEL_SCALE;
        vertices.clear();
        font->AppendQuads(text, position, s, vertices);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, font->GetAtlas());
        glBindVertexArray(VAO);
        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(glm::vec4), vertices.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));

        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D, 0);

        if (!wasBlend) glDisable(GL_BLEND);
    }
};