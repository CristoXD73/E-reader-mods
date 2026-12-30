import XCTest

/// A finger on a virtual iPhone: swipes through the apps and the pictures the way people do, right across the picture.
final class SwipeTest: XCTestCase {
    private func open(_ extra: [String]) -> XCUIApplication {
        continueAfterFailure = false
        let app = XCUIApplication()
        app.launchArguments = ["-demo", "1", "-introSeen", "1", "-tab", "browse"] + extra
        app.launch()
        return app
    }

    private func swipe(_ app: XCUIApplication, up: Bool = true) {
        let low = app.coordinate(withNormalizedOffset: CGVector(dx: 0.4, dy: 0.62)), high = app.coordinate(withNormalizedOffset: CGVector(dx: 0.4, dy: 0.3))
        (up ? low : high).press(forDuration: 0.02, thenDragTo: up ? high : low, withVelocity: .fast, thenHoldForDuration: 0)
    }

    private func wait(_ what: String, _ seconds: Double = 6, _ until: () -> Bool) {
        let end = Date().addingTimeInterval(seconds)
        while Date() < end { if until() { return }; Thread.sleep(forTimeInterval: 0.2) }
        XCTFail(what)
    }

    func testApps() {
        let app = open(["-browse", "Apps", "-appsView", "reels"])
        let first = app.staticTexts["Wordle"].firstMatch, third = app.staticTexts["Manga"].firstMatch
        XCTAssertTrue(first.waitForExistence(timeout: 20))
        wait("The first app is not there.") { first.isHittable }
        swipe(app)
        wait("One swipe up does not leave the first app.") { !first.exists || !first.isHittable }
        swipe(app, up: false)
        wait("One swipe down does not come back.") { first.exists && first.isHittable }
        for _ in 0..<14 { swipe(app); Thread.sleep(forTimeInterval: 0.4) }
        wait("The end is not reached.") { app.staticTexts["You're caught up!"].exists && app.staticTexts["You're caught up!"].isHittable }
        _ = third
    }

    func testPictures() {
        let app = open(["-browse", "Wallpapers"])
        let tiles = app.buttons.matching(NSPredicate(format: "label CONTAINS 'Hokusai'"))
        XCTAssertTrue(tiles.element(boundBy: 3).waitForExistence(timeout: 30))
        // The second row, so that a view that always begins at the top is caught.
        guard let tile = (1..<tiles.count).map({ tiles.element(boundBy: $0) }).first(where: { $0.isHittable && $0.label.contains(", ") && $0.frame.minY > 250 }) else { return XCTFail("No picture to touch.") }
        let title = String(tile.label[..<tile.label.range(of: ", ", options: .backwards)!.lowerBound])
        tile.tap()
        let name = app.staticTexts[title].firstMatch
        XCTAssertTrue(name.waitForExistence(timeout: 8), "Another picture opened than the one that was touched: \(title)")
        wait("The touched picture is not in front.") { name.isHittable }
        for _ in 0..<25 { swipe(app); Thread.sleep(forTimeInterval: 0.3) }
        wait("The swipes do nothing.") { !name.exists || !name.isHittable }
        XCTAssertTrue(app.buttons["Back to all pictures"].isHittable)
        XCTAssertTrue(app.buttons["Send"].firstMatch.exists)
        app.buttons["Back to all pictures"].tap()
        wait("The grid does not come back.") { !app.buttons["Back to all pictures"].exists }
    }
}
