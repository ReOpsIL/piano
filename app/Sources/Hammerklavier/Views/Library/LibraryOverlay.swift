import SwiftUI

/// Presents the library over the instrument: the window behind is blurred and
/// dimmed, the panel springs in from slightly below and smaller.
///
/// The blur is a system material layered over the content rather than a
/// `.blur` on the content itself, so the animated spectrum and meters behind
/// it are not re-rasterised through a Gaussian filter on every frame.
/// Clicking the backdrop closes the library (keeping what is loaded).
struct LibraryOverlay: View {
    @Environment(EngineController.self) private var controller

    /// Preferred panel size; it shrinks to fit smaller windows.
    private static let panelSize = CGSize(width: 920, height: 600)

    var body: some View {
        let browser = controller.browser
        GeometryReader { proxy in
            ZStack {
                if browser.isOpen {
                    backdrop
                        .transition(.opacity)
                        .onTapGesture { browser.close() }
                    LibraryPanel()
                        .frame(width: min(Self.panelSize.width, proxy.size.width - 48),
                               height: min(Self.panelSize.height, proxy.size.height - 72))
                        .transition(.asymmetric(
                            insertion: .scale(scale: 0.94).combined(with: .opacity).combined(with: .offset(y: 14)),
                            removal: .scale(scale: 0.97).combined(with: .opacity)))
                }
            }
            .frame(width: proxy.size.width, height: proxy.size.height)
        }
        // Closed (or closing), the overlay must never intercept clicks meant
        // for the instrument underneath.
        .allowsHitTesting(browser.isOpen)
        .ignoresSafeArea()
    }

    private var backdrop: some View {
        Rectangle()
            .fill(.ultraThinMaterial)
            .overlay(Color.black.opacity(0.42))
            .overlay {
                RadialGradient(colors: [Palette.accent.opacity(0.06), .clear],
                               center: .center, startRadius: 0, endRadius: 600)
            }
            .ignoresSafeArea()
            .accessibilityHidden(true)
    }
}
