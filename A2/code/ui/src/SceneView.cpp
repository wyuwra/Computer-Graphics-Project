/**
 * SceneView.cpp: 场景视图实现文件
 * 实现渲染结果显示和鼠标交互
 */

#include "SceneView.h"

namespace FluidSimulation {

	/**
	 * 默认构造函数
	 */
	SceneView::SceneView() {

	}

	/**
	 * 构造函数
	 * @param window GLFW窗口
	 */
	SceneView::SceneView(GLFWwindow* window) {
		this->window = window;
        glfwMakeContextCurrent(window);
        texture = -1;   // 初始化为-1，表示无纹理
	}

	/**
	 * 显示场景视图
	 * 绘制渲染纹理并处理鼠标交互（旋转、移动、缩放相机）
	 */
	void SceneView::display() {

		ImGui::SetNextWindowPos(ImVec2(8,8), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(630,682), ImGuiCond_FirstUseEver);
        ImGui::Begin("Scene", NULL, ImGuiWindowFlags_NoCollapse);

        ImVec2 windowSize = ImGui::GetWindowSize();

        if (Manager::getInstance().getMethod() != NULL) {
            auto* method = Manager::getInstance().getMethod();
            if (simulating) method->simulate();
            texture = method->getRenderedTexture();
            Glb::Timer::getInstance().timeFPS();
            ImGui::Text(("FPS: " + Glb::Timer::getInstance().getFPS()).c_str());
        }


        // show image
        ImGui::SetCursorPosX((windowSize.x - imageWidth) * 0.5f);
        ImGui::SetCursorPosY(55);
        ImVec2 imageSize(imageWidth, imageHeight);
        if (Manager::getInstance().getMethod() == NULL) {
            ImGui::Image(NULL, imageSize);
        }
        else { 
            int id=Manager::getInstance().getMethod()->id;
            bool topLeft=(id==0 || id==2);
            ImGui::Image((ImTextureID)(intptr_t)texture,imageSize,
                         ImVec2(0,topLeft?0:1), ImVec2(1,topLeft?1:0));
        }

        if (ImGui::IsItemHovered() && Manager::getInstance().getMethod() != NULL) {

            glfwGetCursorPos(window, &mouseX, &mouseY);

            Glb::Camera::getInstance().ProcessScale(static_cast<float>(ImGui::GetIO().MouseWheel));

            if (ImGui::IsMouseDragging(0, 0.0f)) {
                if (!isLeftMouseDragging) {
                    isLeftMouseDragging = true;
                    lastMouseX = mouseX;
                    lastMouseY = mouseY;
                }
                float deltaX = (float)(mouseX - lastMouseX);
                float deltaY = (float)(mouseY - lastMouseY);

                Glb::Camera::getInstance().ProcessRotate(glm::vec2(deltaX, deltaY));
                
                lastMouseX = mouseX;
                lastMouseY = mouseY;
            }
            else {
                isLeftMouseDragging = false;
            }

            if (ImGui::IsMouseDragging(1, 0.0f)) {
                if (!isRightMouseDragging) {
                    isRightMouseDragging = true;
                    lastMouseX = mouseX;
                    lastMouseY = mouseY;
                }
                float deltaX = (float)(mouseX - lastMouseX);
                float deltaY = (float)(mouseY - lastMouseY);

                Glb::Camera::getInstance().ProcessMove(glm::vec2(deltaX, deltaY));

                lastMouseX = mouseX;
                lastMouseY = mouseY;
            }
            else {
                isRightMouseDragging = false;
            }
        }

		ImGui::End();
	}
}