/*
 * hello - the smallest Tyra game that runs unchanged on PS2 and on PC
 * (docs/pc-target.md). A textured, lit crate and an untextured pine on a slow
 * turntable, drawn through the ordinary StaticPipeline. The engine is the
 * same on both; only the hardware layer under it differs (vendor/tyra/pc).
 *
 * Assets: Prop_Crate + wood.png from Quaternius' Medieval Village pack
 * (CC0 1.0), pine.obj from examples/procedural - both as in examples/.
 */
#include <tyra>
#include <memory>

using namespace Tyra;

class Hello : public Game {
 public:
  explicit Hello(Engine* e) : engine(e) {}

  void init() override {
    engine->renderer.setClearScreenColor(Color(24.0F, 26.0F, 40.0F));

    auto crateData = ObjLoader::load(FileUtils::fromCwd("crate.obj"));
    crate = std::make_unique<StaticMesh>(crateData.get());
    engine->renderer.getTextureRepository().addByMesh(
        crate.get(), FileUtils::getCwd(), "png");
    crate->translation.translateX(-0.9F);
    crate->translation.translateZ(1.0F);

    auto pineData = ObjLoader::load(FileUtils::fromCwd("pine.obj"));
    pine = std::make_unique<StaticMesh>(pineData.get());
    pine->translation.translateX(1.0F);
    pine->translation.translateZ(-1.0F);

    pipeline.setRenderer(&engine->renderer.core);

    // One warm key light and a cool ambient. The VU1 lighting reads the three
    // direction vectors as the ROWS of a matrix: light 0 shines from
    // (dirDirs[0].x, dirDirs[1].x, dirDirs[2].x) - here up, right and front.
    ambient = Color(30.0F, 32.0F, 46.0F);
    dirColors[0] = Color(115.0F, 100.0F, 80.0F);
    dirColors[1] = Color(0.0F, 0.0F, 0.0F);
    dirColors[2] = Color(0.0F, 0.0F, 0.0F);
    dirDirs[0] = Vec4(0.6F, 0.0F, 0.0F);
    dirDirs[1] = Vec4(0.7F, 0.0F, 0.0F);
    dirDirs[2] = Vec4(0.4F, 0.0F, 0.0F);
    lighting.ambientColor = &ambient;
    lighting.directionalColors = dirColors;
    lighting.directionalDirections = dirDirs;
    litOptions.lighting = &lighting;
    litOptions.shadingType = TyraShadingGouraud;
    lookAt = Vec4(0.0F, 0.9F, 0.0F);
  }

  void loop() override {
    // Left stick (or A/D on a keyboard) turns the camera; it drifts on its
    // own otherwise.
    const auto& stick = engine->pad.getLeftJoyPad();
    angle += stick.isMoved ? (stick.h - 127.0F) / 127.0F * 0.04F : 0.006F;
    cameraPos = Vec4(Math::sin(angle) * 7.0F, 2.6F, Math::cos(angle) * 7.0F);

    engine->renderer.beginFrame(CameraInfo3D(&cameraPos, &lookAt));
    engine->renderer.renderer3D.usePipeline(pipeline);
    pipeline.render(crate.get(), litOptions);
    pipeline.render(pine.get(), litOptions);
    engine->renderer.endFrame();
  }

 private:
  Engine* engine;
  std::unique_ptr<StaticMesh> crate, pine;
  StaticPipeline pipeline;
  StaPipOptions litOptions;
  PipelineLightingOptions lighting;
  Color ambient;
  Color dirColors[3];
  Vec4 dirDirs[3];
  Vec4 cameraPos, lookAt;
  float angle = 0.6F;
};

int main() {
  Engine engine;
  Hello game(&engine);
  engine.run(&game);
  return 0;
}
