// Project tests only: no media bytes and no playback.
for (const id of ["v", "a"]) {
    for (const field of ["buffered", "seekable", "played"]) {
        const label = id + "." + field;
        function ranges() { return document.getElementById(id)[field]; }
        test(() => assert_equals(ranges().length, 0), label + " empty");
        test(() => assert_true(ranges() instanceof TimeRanges), label + " interface");
        test(() => assert_equals(Object.prototype.toString.call(ranges()), "[object TimeRanges]"), label + " brand");
        test(() => {
            const a = ranges(), b = ranges();
            assert_equals(a.length, 0);
            assert_equals(b.length, 0);
            assert_not_equals(a, b);
        }, label + " snapshot identity");
        for (const key of ["start","end"]) {
            test(() => {
                const r = ranges();
                assert_equals(typeof r[key], "function");
                let error;
                try { r[key](0); } catch (caught) { error = caught; }
                assert_true(error instanceof DOMException);
                assert_equals(error.name, "IndexSizeError");
                assert_equals(error.code, 1);
            }, label + " " + key + "(0)");
            test(() => {
                const r = ranges();
                assert_equals(typeof r[key], "function");
                assert_throws_js(TypeError, () => r[key]());
            }, label + " " + key + " missing argument");
        }
    }
}
