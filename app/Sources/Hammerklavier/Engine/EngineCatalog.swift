import PianoEngine

/// Static engine-library metadata: the parameter table, the display groups and
/// the factory presets.
///
/// These calls describe the *library*, not an engine instance, so they are
/// static. They live on `EngineHandle` anyway so that every C call in the app
/// still goes through one type. The C strings they expose have static
/// lifetime (see `hk_engine.h`), so callers may convert them at leisure.
extension EngineHandle {
    /// Every parameter description, paired with its C index. Indices that fail
    /// to load are skipped.
    static func parameterInfos() -> [(index: Int, info: hk_param_info)] {
        (0..<Int(hk_param_count())).compactMap { index in
            var info = hk_param_info()
            guard hk_param_get_info(Int32(index), &info) else { return nil }
            return (index, info)
        }
    }

    /// Display groups in the engine's recommended display order.
    static func groupInfos() -> [hk_group_info] {
        (0..<Int(hk_group_count())).compactMap { index in
            var info = hk_group_info()
            guard hk_group_get_info(Int32(index), &info) else { return nil }
            return info
        }
    }

    /// Factory preset descriptions, paired with their C index.
    static func presetInfos() -> [(index: Int, info: hk_preset_info)] {
        (0..<Int(hk_preset_count())).compactMap { index in
            var info = hk_preset_info()
            guard hk_preset_get_info(Int32(index), &info) else { return nil }
            return (index, info)
        }
    }

    /// Converts a possibly-NULL static C string to a Swift string.
    static func string(_ pointer: UnsafePointer<CChar>?) -> String {
        guard let pointer else { return "" }
        return String(cString: pointer)
    }
}
