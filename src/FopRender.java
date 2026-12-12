// SPDX-License-Identifier: Apache-2.0

import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.net.URI;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Instant;
import java.util.Date;
import java.util.HashSet;
import java.util.Set;
import javax.xml.XMLConstants;
import javax.xml.parsers.DocumentBuilderFactory;
import javax.xml.transform.TransformerException;
import javax.xml.transform.TransformerFactory;
import javax.xml.transform.sax.SAXResult;
import javax.xml.transform.stream.StreamSource;
import org.apache.fop.apps.FopConfParser;
import org.apache.fop.apps.MimeConstants;
import org.apache.fop.events.EventFormatter;
import org.apache.fop.events.model.EventSeverity;
import org.apache.xmlgraphics.io.Resource;
import org.apache.xmlgraphics.io.ResourceResolver;
import org.w3c.dom.Element;

final class FopRender {
    private static final Set<String> OVERFLOW_EVENTS = Set.of(
        "lineOverflows", "objectTooWide", "regionOverflow", "rowTooTall",
        "staticRegionOverflow", "viewportBPDOverflow", "viewportIPDOverflow"
    );

    private static final class PublicationResources implements ResourceResolver {
        private final Path root;
        private final Set<Path> fonts;

        PublicationResources(Path root, Set<Path> fonts) {
            this.root = root;
            this.fonts = fonts;
        }

        @Override
        public Resource getResource(URI uri) throws IOException {
            if (!"file".equalsIgnoreCase(uri.getScheme()) || uri.getAuthority() != null) {
                throw new IOException("Publication resources must be local: " + uri);
            }
            Path resource = Path.of(uri).toRealPath();
            if (!resource.startsWith(root) && !fonts.contains(resource)) {
                throw new IOException("Resource outside publication directory: " + uri);
            }
            return new Resource(Files.newInputStream(resource));
        }

        @Override
        public OutputStream getOutputStream(URI uri) throws IOException {
            throw new IOException("Unexpected renderer resource output: " + uri);
        }
    }

    public static void main(String[] args) {
        if (args.length < 3 || args.length > 4) {
            System.err.println("Usage: FopRender.java INPUT.fo OUTPUT.pdf UNICODE-FONT.ttf [FONT-MAP.xml]");
            System.exit(2);
        }
        try {
            render(Path.of(args[0]).toRealPath(), Path.of(args[1]), Path.of(args[2]).toRealPath(),
                args.length == 4 ? Path.of(args[3]).toRealPath() : null);
        } catch (Exception error) {
            while (error instanceof TransformerException && error.getCause() instanceof Exception cause) {
                error = cause;
            }
            System.err.println("Apache FOP: " + error.getMessage());
            System.exit(1);
        }
    }

    private static String attribute(String value) {
        return value.replace("&", "&amp;").replace("<", "&lt;").replace("\"", "&quot;");
    }

    private static String mappedFonts(Path map, Set<Path> allowedFonts) throws Exception {
        var parser = DocumentBuilderFactory.newDefaultInstance();
        parser.setFeature("http://apache.org/xml/features/disallow-doctype-decl", true);
        parser.setAttribute(XMLConstants.ACCESS_EXTERNAL_DTD, "");
        parser.setAttribute(XMLConstants.ACCESS_EXTERNAL_SCHEMA, "");
        var document = parser.newDocumentBuilder().parse(map.toFile());
        var fonts = document.getElementsByTagName("font");
        var config = new StringBuilder();
        for (int i = 0; i < fonts.getLength(); ++i) {
            var entry = (Element) fonts.item(i);
            var uri = map.getParent().toUri().resolve(entry.getAttribute("embed-url"));
            if (!"file".equals(uri.getScheme()) || uri.getAuthority() != null ||
                uri.getQuery() != null || uri.getFragment() != null) {
                throw new IOException("Font map requires a local font file: " + uri);
            }
            var file = Path.of(uri).toRealPath();
            if (!Files.isRegularFile(file)) {
                throw new IOException("Expected a font file: " + file);
            }
            allowedFonts.add(file);
            config.append("<font embed-url=\"").append(attribute(file.toUri().toASCIIString())).append("\">");
            var triplets = entry.getElementsByTagName("font-triplet");
            for (int j = 0; j < triplets.getLength(); ++j) {
                var triplet = (Element) triplets.item(j);
                config.append("<font-triplet");
                for (String key : new String[]{"name", "style", "weight"}) {
                    config.append(' ').append(key).append("=\"")
                        .append(attribute(triplet.getAttribute(key))).append('"');
                }
                config.append("/>");
            }
            config.append("</font>");
        }
        return config.toString();
    }

    private static void render(Path input, Path output, Path font, Path fontMap) throws Exception {
        Path root = input.getParent();
        var fonts = new HashSet<Path>();
        fonts.add(font);
        String extraFonts = fontMap == null ? "" : mappedFonts(fontMap, fonts);
        String config = """
            <fop version="1.0">
              <use-cache>false</use-cache>
              <renderers><renderer mime="application/pdf"><fonts>
                <font embed-url="%s">
                  <font-triplet name="Formewright Unicode" style="normal" weight="normal"/>
                  <font-triplet name="Formewright Unicode" style="normal" weight="bold"/>
                  <font-triplet name="Formewright Unicode" style="italic" weight="normal"/>
                  <font-triplet name="Formewright Unicode" style="italic" weight="bold"/>
                </font>
                %s
              </fonts></renderer></renderers>
            </fop>
            """.formatted(attribute(font.toUri().toASCIIString()), extraFonts);
        var configuration = new ByteArrayInputStream(config.getBytes(StandardCharsets.UTF_8));
        var factory = new FopConfParser(configuration, root.toUri(), new PublicationResources(root, fonts))
            .getFopFactoryBuilder().build();
        var agent = factory.newFOUserAgent();
        agent.setCreationDate(Date.from(Instant.EPOCH));
        var warnings = new HashSet<String>();
        agent.getEventBroadcaster().addEventListener(event -> {
            var severity = event.getSeverity();
            if (severity == EventSeverity.ERROR || severity == EventSeverity.FATAL
                || OVERFLOW_EVENTS.contains(event.getEventKey())
                || event.getEventKey().endsWith(".glyphNotAvailable")) {
                throw new IllegalStateException(EventFormatter.format(event));
            }
            if (severity == EventSeverity.WARN) {
                String message = EventFormatter.format(event);
                if (warnings.add(message)) {
                    System.err.println(message);
                }
            }
        });

        var xml = TransformerFactory.newDefaultInstance();
        xml.setFeature(XMLConstants.FEATURE_SECURE_PROCESSING, true);
        xml.setAttribute(XMLConstants.ACCESS_EXTERNAL_DTD, "");
        xml.setAttribute(XMLConstants.ACCESS_EXTERNAL_STYLESHEET, "");
        try (var contents = Files.newInputStream(input);
             var pdf = Files.newOutputStream(output)) {
            var renderer = factory.newFop(MimeConstants.MIME_PDF, agent, pdf);
            var source = new StreamSource(contents, input.toUri().toString());
            xml.newTransformer().transform(source, new SAXResult(renderer.getDefaultHandler()));
        }
    }
}
