"""Run inside Unreal Editor after building the TrailAudio bank."""

import json
from pathlib import Path

import unreal


SOURCE = Path(unreal.Paths.project_dir()).resolve() / "ArtSource" / "TrailAudio"
DEST = "/Game/Audio/Trail"


def main():
    manifest = json.loads((SOURCE / "manifest.json").read_text(encoding="utf8"))
    cues = manifest["sounds"]
    if len(cues) != 29 or len({cue["name"] for cue in cues}) != len(cues):
        raise RuntimeError("Invalid trail audio inventory")
    tasks = []
    for cue in cues:
        name = cue["name"]
        wav = SOURCE / (name + ".wav")
        if not wav.is_file() or wav.stat().st_size != cue["file_bytes"]:
            raise RuntimeError("Missing or partial trail audio " + str(wav))
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(wav))
        task.set_editor_property("destination_path", DEST)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", False)
        tasks.append(task)
    unreal.EditorAssetLibrary.make_directory(DEST)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for cue, task in zip(cues, tasks):
        path = DEST + "/" + cue["name"]
        wave = unreal.load_asset(path)
        if not task.get_editor_property("imported_object_paths") or not isinstance(wave, unreal.SoundWave):
            raise RuntimeError("Expected SoundWave " + path)
        wave.set_editor_property("looping", cue["looping"])
        if cue["looping"]:
            wave.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
        if not unreal.EditorAssetLibrary.save_loaded_asset(wave, only_if_is_dirty=False):
            raise RuntimeError("Failed saving " + path)
        unreal.log("TRAIL_AUDIO_IMPORTED " + path + " loop=" + str(cue["looping"]))
    unreal.log("TRAIL_AUDIO_IMPORT_COMPLETE count=" + str(len(cues)))


if __name__ == "__main__":
    main()
