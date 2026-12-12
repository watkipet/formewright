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

final class FopRender {
    private static final Set<String> OVERFLOW_EVENTS = Set.of(
        "lineOverflows", "objectTooWide", "regionOverflow", "rowTooTall",
        "staticRegionOverflow", "viewportBPDOverflow", "viewportIPDOverflow"
    );

    private static final class PublicationResources implements ResourceResolver {
        private final Path root;
        private final Path font;

        PublicationResources(Path root, Path font) {
            this.root = root;
            this.font = font;
        }

        @Override
        public Resource getResource(URI uri) throws IOException {
            if (!"file".equalsIgnoreCase(uri.getScheme()) || uri.getAuthority() != null) {
                throw new IOException("Publication resources must be local: " + uri);
            }
            Path resource = Path.of(uri).toRealPath();
            if (!resource.startsWith(root) && !resource.equals(font)) {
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
        if (args.length != 3) {
            System.err.println("Usage: FopRender.java INPUT.fo OUTPUT.pdf UNICODE-FONT.ttf");
            System.exit(2);
        }
        try {
            render(Path.of(args[0]).toRealPath(), Path.of(args[1]), Path.of(args[2]).toRealPath());
        } catch (Exception error) {
            while (error instanceof TransformerException && error.getCause() instanceof Exception cause) {
                error = cause;
            }
            System.err.println("Apache FOP: " + error.getMessage());
            System.exit(1);
        }
    }

    private static void render(Path input, Path output, Path font) throws Exception {
        Path root = input.getParent();
        String fontUri = font.toUri().toASCIIString().replace("&", "&amp;");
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
              </fonts></renderer></renderers>
            </fop>
            """.formatted(fontUri);
        var configuration = new ByteArrayInputStream(config.getBytes(StandardCharsets.UTF_8));
        var factory = new FopConfParser(configuration, root.toUri(), new PublicationResources(root, font))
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
